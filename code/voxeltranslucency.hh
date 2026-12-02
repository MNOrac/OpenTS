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
#include "rgb.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace VoxelTranslucency
{
	// Lookup-table cells for the 5-bit-per-channel RGB quantization used by the compositor.
	constexpr std::size_t PALETTE_COLOR_LOOKUP_SIZE = 32 * 32 * 32;

	// Parsed per-section opacity settings; invalid entries are recorded and replaced with 100.
	struct ParsedList {
		std::vector<unsigned char> Values;		// One value per list entry, in percent.
		std::vector<std::string> InvalidValues;	// Original text for entries replaced with 100.
	};

	// Palette and nearest-color lookup used while resolving voxel-section fragments.
	struct PaletteBlendContext {
		RGBStruct const * Palette;				// Palette colors, with the house remap where supplied.
		unsigned char const * ColorLookup;		// Maps quantized RGB values back to palette indices.
	};

	// Parses comma-separated section opacities; supported values are 0, 25, 50, 75, and 100.
	ParsedList Parse_List(std::string_view value);

	// Copies a source palette and replaces its remap band with the 16 supplied house colors.
	void Build_Palette_With_Remap(
		RGBStruct const * source_palette,
		RGBStruct const * remap_palette,
		int remap_start,
		int remap_end,
		RGBStruct * output_palette);

	// Builds a 5-bit RGB lookup that selects the nearest nontransparent palette entry.
	void Build_Palette_Color_Lookup(RGBStruct const * palette, unsigned char * lookup);

	// Blends one palette-indexed fragment over the accumulated pixel and quantizes the result.
	FragmentCompositing::CompositedPixel Blend_Palette_Fragment(
		FragmentCompositing::CompositedPixel const & behind,
		FragmentCompositing::Fragment const & front,
		void * context);
}
