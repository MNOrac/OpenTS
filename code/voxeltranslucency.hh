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
	constexpr std::size_t PALETTE_COLOR_LOOKUP_SIZE = 32 * 32 * 32;

	struct ParsedList {
		std::vector<unsigned char> Values;
		std::vector<std::string> InvalidValues;
	};

	struct PaletteBlendContext {
		RGBStruct const * Palette;
		unsigned char const * ColorLookup;
	};

	ParsedList Parse_List(std::string_view value);
	void Build_Palette_With_Remap(
		RGBStruct const * source_palette,
		RGBStruct const * remap_palette,
		int remap_start,
		int remap_end,
		RGBStruct * output_palette);
	void Build_Palette_Color_Lookup(RGBStruct const * palette, unsigned char * lookup);
	FragmentCompositing::CompositedPixel Blend_Palette_Fragment(
		FragmentCompositing::CompositedPixel const & behind,
		FragmentCompositing::Fragment const & front,
		void * context);
}
