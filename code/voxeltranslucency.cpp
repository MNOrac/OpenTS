/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "voxeltranslucency.hh"
#include "voxel.hh"

#include <algorithm>
#include <charconv>
#include <cctype>


/// <summary>
/// Parses translucency percentages, stores their inverse opacity, and records invalid entries.
/// Invalid entries use full opacity; an empty value produces no entries.
/// </summary>
/// <param name="value">The list text from the art configuration, or an empty string when omitted.</param>
/// <returns>One opacity per entry, with invalid entries replaced by full opacity.</returns>
VoxelTranslucency::ParsedList VoxelTranslucency::Parse_List(std::string_view value)
{
	ParsedList result;
	std::size_t start = 0;

	while (start < value.size()) {
		std::size_t end = value.find(',', start);
		if (end == std::string_view::npos) {
			end = value.size();
		}

		std::string_view token = value.substr(start, end - start);
		std::string_view raw_token = token;
		while (!token.empty() && std::isspace(static_cast<unsigned char>(token.front()))) {
			token.remove_prefix(1);
		}
		while (!token.empty() && std::isspace(static_cast<unsigned char>(token.back()))) {
			token.remove_suffix(1);
		}

		int translucency = 100;
		auto parsed = std::from_chars(token.data(), token.data() + token.size(), translucency);
		if (token.empty() || parsed.ec != std::errc() || parsed.ptr != token.data() + token.size()
			|| (translucency != 0 && translucency != 25 && translucency != 50 && translucency != 75 && translucency != 100)) {
			result.Values.push_back(100);
			result.InvalidValues.emplace_back(raw_token);
		} else {
			result.Values.push_back(static_cast<unsigned char>(100 - translucency));
		}

		if (end == value.size()) {
			break;
		}
		start = end + 1;
	}

	return(result);
}


/// <summary>
/// Selects the engine's supported translucency level for a nonzero opacity.
/// </summary>
/// <param name="opacity">The pixel's visible opacity percentage.</param>
/// <returns>The 25%, 50%, or 75% translucency level, or zero for an opaque pixel.</returns>
unsigned char VoxelTranslucency::Select_Blit_Translucency(unsigned char opacity)
{
	if (opacity < 38) {
		return(75);
	}
	if (opacity < 63) {
		return(50);
	}
	if (opacity < 88) {
		return(25);
	}
	return(0);
}


/// <summary>
/// Replaces visible colors with their palette lookup results and clears empty pixels in place.
/// </summary>
/// <param name="colors">The section's palette indices, with zero marking an empty pixel.</param>
/// <param name="opacities">The section's percentage opacities, with zero marking an empty pixel.</param>
/// <param name="pixel_count">The number of entries in each buffer.</param>
/// <param name="context">The palette and matching lookups used to resolve visible pixels.</param>
void VoxelTranslucency::Resolve_Single_Section_Pixels(
	unsigned char * colors, unsigned char * opacities, std::size_t pixel_count, PaletteBlendContext & context)
{
	for (std::size_t pixel = 0; pixel < pixel_count; pixel++) {
		if (colors[pixel] == 0 || opacities[pixel] == 0) {
			colors[pixel] = 0;
			opacities[pixel] = 0;
		} else {
			FragmentCompositing::CompositedPixel const result = Blend_Palette_Fragment(
				{ 0, 0 }, { 0, colors[pixel], opacities[pixel] }, &context);
			colors[pixel] = static_cast<unsigned char>(result.Color);
			opacities[pixel] = result.Opacity;
		}
	}
}


/// <summary>
/// Queues visible pixels within the bounds and optionally clears the bounds in all three buffers.
/// </summary>
/// <param name="compositor">The compositor receiving the section's fragments.</param>
/// <param name="colors">The section's palette indices, with zero marking an empty pixel.</param>
/// <param name="opacities">The section's percentage opacities, with zero marking an empty pixel.</param>
/// <param name="depths">The section's depth values.</param>
/// <param name="stride">The buffer width in pixels.</param>
/// <param name="bounds">A rectangle within the buffers and the compositor's pixel range.</param>
/// <param name="clear">Whether to clear all three buffers within the rectangle after collection.</param>
void VoxelTranslucency::Collect_Section_Fragments(
	FragmentCompositing::Compositor & compositor, unsigned char * colors, unsigned char * opacities,
	unsigned char * depths, int stride, Rect const & bounds, bool clear)
{
	for (int y = bounds.Y; y < bounds.Y + bounds.Height; y++) {
		int const first = y * stride + bounds.X;
		int const last = first + bounds.Width;
		for (int pixel = first; pixel < last; pixel++) {
			if (colors[pixel] != 0 && opacities[pixel] != 0) {
				bool const added = compositor.Add_Fragment(pixel, depths[pixel], colors[pixel], opacities[pixel]);
				assert(added);
				(void)added;
			}
		}
		if (clear) {
			std::fill(colors + first, colors + last, 0);
			std::fill(opacities + first, opacities + last, 0);
			std::fill(depths + first, depths + last, 0);
		}
	}
}


/// <summary>
/// Clears the output buffers and writes the composited colors and opacities into them.
/// </summary>
/// <param name="compositor">The compositor holding the section fragments.</param>
/// <param name="colors">Receives the resolved palette indices.</param>
/// <param name="opacities">Receives the resolved percentage opacities.</param>
/// <param name="pixel_count">The size of each output buffer and the compositor's pixel range.</param>
/// <param name="context">The palette and matching lookups used for blending.</param>
/// <returns>False if the pixel count differs from the compositor's range; the buffers remain cleared.</returns>
bool VoxelTranslucency::Resolve_Section_Fragments(
	FragmentCompositing::Compositor & compositor, unsigned char * colors, unsigned char * opacities,
	std::size_t pixel_count, PaletteBlendContext & context)
{
	struct Output {
		unsigned char * Colors;
		unsigned char * Opacities;
	};
	Output output = { colors, opacities };
	std::fill_n(colors, pixel_count, 0);
	std::fill_n(opacities, pixel_count, 0);
	return(compositor.Resolve_Active(pixel_count, Blend_Palette_Fragment, &context,
		[](std::size_t pixel_index, FragmentCompositing::CompositedPixel const & pixel, void * sink_context) {
			Output & destination = *static_cast<Output *>(sink_context);
			destination.Colors[pixel_index] = static_cast<unsigned char>(pixel.Color);
			destination.Opacities[pixel_index] = pixel.Opacity;
		}, &output));
}


/// <summary>
/// Copies a source palette and substitutes the house colors across the voxel remap band.
/// Each remap-band entry maps proportionally onto the supplied 16-color ramp.
/// An invalid remap range leaves the copied palette unchanged.
/// </summary>
/// <param name="source_palette">The original voxel palette.</param>
/// <param name="remap_palette">The 16 colors for the active house.</param>
/// <param name="remap_start">The first remappable voxel palette index.</param>
/// <param name="remap_end">The last remappable voxel palette index.</param>
/// <param name="output_palette">Receives the copied palette with its remap band replaced.</param>
void VoxelTranslucency::Build_Palette_With_Remap(
	RGBStruct const * source_palette,
	RGBStruct const * remap_palette,
	int remap_start,
	int remap_end,
	RGBStruct * output_palette)
{
	for (int index = 0; index < VOXEL_PALETTE_SIZE; index++) {
		output_palette[index] = source_palette[index];
	}

	if (remap_start < 0 || remap_end < remap_start || remap_end >= VOXEL_PALETTE_SIZE) {
		return;
	}

	int const remap_count = remap_end - remap_start;
	for (int index = remap_start; index <= remap_end; index++) {
		int const remap_index = remap_count == 0 ? 0 : (index - remap_start) * 15 / remap_count;
		output_palette[index] = remap_palette[remap_index];
	}
}


/// <summary>
/// Builds a lookup from quantized RGB values to their nearest nontransparent palette entry.
/// Palette index zero remains reserved for transparent pixels.
/// </summary>
/// <param name="palette">The colors to search.</param>
/// <param name="lookup">Receives one palette index for each 5-bit RGB value.</param>
void VoxelTranslucency::Build_Palette_Color_Lookup(RGBStruct const * palette, unsigned char * lookup)
{
	for (unsigned int red = 0; red < 32; red++) {
		for (unsigned int green = 0; green < 32; green++) {
			for (unsigned int blue = 0; blue < 32; blue++) {
				int sample_red = static_cast<int>(red * 8 + 4);
				int sample_green = static_cast<int>(green * 8 + 4);
				int sample_blue = static_cast<int>(blue * 8 + 4);
				int closest_color = 1;
				int closest_distance = 3 * 255 * 255 + 1;

				for (int color = 1; color < VOXEL_PALETTE_SIZE; color++) {
					int red_delta = sample_red - palette[color].Red;
					int green_delta = sample_green - palette[color].Green;
					int blue_delta = sample_blue - palette[color].Blue;
					int distance = red_delta * red_delta + green_delta * green_delta + blue_delta * blue_delta;
					if (distance < closest_distance) {
						closest_distance = distance;
						closest_color = color;
					}
				}

				unsigned int lookup_index = (red << 10) | (green << 5) | blue;
				lookup[lookup_index] = static_cast<unsigned char>(closest_color);
			}
		}
	}
}


/// <summary>
/// Builds the quantized lookup result for each palette index.
/// Rebuild it when the palette or its color lookup changes.
/// </summary>
/// <param name="palette">The palette used by the blend context.</param>
/// <param name="color_lookup">The matching 5-bit RGB lookup.</param>
/// <param name="lookup">Receives one lookup result per palette index.</param>
void VoxelTranslucency::Build_Palette_Index_Lookup(
	RGBStruct const * palette, unsigned char const * color_lookup, unsigned char * lookup)
{
	for (int index = 0; index < VOXEL_PALETTE_SIZE; index++) {
		RGBStruct const & color = palette[index];
		unsigned int const lookup_index = ((color.Red >> 3) << 10) | ((color.Green >> 3) << 5) | (color.Blue >> 3);
		lookup[index] = color_lookup[lookup_index];
	}
}


/// <summary>
/// Blends a palette-indexed fragment over the accumulated pixel using percentage coverage.
/// The color lookup maps the blended RGB value back to an index for the outer draw blitter.
/// </summary>
/// <param name="behind">The color and coverage already accumulated at this pixel.</param>
/// <param name="front">The next fragment, ordered from farther to nearer.</param>
/// <param name="context">A palette and matching nearest-color lookup.</param>
/// <returns>The blended palette index and resulting coverage.</returns>
FragmentCompositing::CompositedPixel VoxelTranslucency::Blend_Palette_Fragment(
	FragmentCompositing::CompositedPixel const & behind,
	FragmentCompositing::Fragment const & front,
	void * context)
{
	PaletteBlendContext const * blend_context = static_cast<PaletteBlendContext const *>(context);
	unsigned int front_opacity = front.Opacity;
	if ((behind.Opacity == 0 && front_opacity != 0) || front_opacity == 100) {
		return(FragmentCompositing::CompositedPixel{ blend_context->PaletteIndexLookup[front.Color], front.Opacity });
	}

	unsigned int back_weight = behind.Opacity * (100 - front_opacity);
	unsigned int coverage = front_opacity * 100 + back_weight;

	if (coverage == 0) {
		FragmentCompositing::CompositedPixel empty = { 0, 0 };
		return(empty);
	}

	RGBStruct const & front_color = blend_context->Palette[front.Color];
	RGBStruct const & back_color = blend_context->Palette[behind.Color];
	// Integer weights preserve the percentage coverage while avoiding floating-point palette math.
	unsigned int red = (front_color.Red * front_opacity * 100 + back_color.Red * back_weight + coverage / 2) / coverage;
	unsigned int green = (front_color.Green * front_opacity * 100 + back_color.Green * back_weight + coverage / 2) / coverage;
	unsigned int blue = (front_color.Blue * front_opacity * 100 + back_color.Blue * back_weight + coverage / 2) / coverage;
	unsigned int lookup_index = ((red >> 3) << 10) | ((green >> 3) << 5) | (blue >> 3);

	FragmentCompositing::CompositedPixel result;
	result.Color = blend_context->ColorLookup[lookup_index];
	result.Opacity = static_cast<unsigned char>((coverage + 50) / 100);
	return(result);
}
