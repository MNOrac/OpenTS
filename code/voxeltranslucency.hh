/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "fragmentcompositor.hh"
#include "rect.h"
#include "rgb.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace VoxelTranslucency
{
	// Lookup-table cells for the 5-bit-per-channel RGB quantization used by the compositor.
	constexpr std::size_t PALETTE_COLOR_LOOKUP_SIZE = 32 * 32 * 32;

	// Parsed section translucency settings converted to opacity; invalid entries are fully opaque.
	struct ParsedList {
		std::vector<unsigned char> Values;		// One opacity per list entry, in percent.
		std::vector<std::string> InvalidValues;	// Original text for entries replaced with full opacity.
	};

	// Palette and nearest-color lookup used while resolving voxel-section fragments.
	struct PaletteBlendContext {
		RGBStruct const * Palette;				// Palette colors, with the house remap where supplied.
		unsigned char const * ColorLookup;		// Maps quantized RGB values back to palette indices.
		unsigned char const * PaletteIndexLookup;	// Quantized result for each palette index.
	};

	// Parses comma-separated translucency percentages and returns their inverse opacity.
	ParsedList Parse_List(std::string_view value);

	// Maps nonzero visible opacity to the nearest translucency level supported by voxel blitters.
	unsigned char Select_Blit_Translucency(unsigned char opacity);

	void Resolve_Single_Section_Pixels(
		unsigned char * colors, unsigned char * opacities, std::size_t pixel_count, PaletteBlendContext & context);

	void Collect_Section_Fragments(
		FragmentCompositing::Compositor & compositor, unsigned char * colors, unsigned char * opacities,
		unsigned char * depths, int stride, Rect const & bounds, bool clear);

	bool Resolve_Section_Fragments(
		FragmentCompositing::Compositor & compositor, unsigned char * colors, unsigned char * opacities,
		std::size_t pixel_count, PaletteBlendContext & context);

	// Copies a source palette and replaces its remap band with the 16 supplied house colors.
	void Build_Palette_With_Remap(
		RGBStruct const * source_palette,
		RGBStruct const * remap_palette,
		int remap_start,
		int remap_end,
		RGBStruct * output_palette);

	// Builds a 5-bit RGB lookup that selects the nearest nontransparent palette entry.
	void Build_Palette_Color_Lookup(RGBStruct const * palette, unsigned char * lookup);

	void Build_Palette_Index_Lookup(RGBStruct const * palette, unsigned char const * color_lookup, unsigned char * lookup);

	// Blends one palette-indexed fragment over the accumulated pixel and quantizes the result.
	FragmentCompositing::CompositedPixel Blend_Palette_Fragment(
		FragmentCompositing::CompositedPixel const & behind,
		FragmentCompositing::Fragment const & front,
		void * context);
}
