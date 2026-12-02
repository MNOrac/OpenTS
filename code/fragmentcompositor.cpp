/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "fragmentcompositor.hh"

#include <algorithm>


FragmentCompositing::Compositor::Compositor(std::size_t pixel_count) :
	PixelCount(0),
	NextSubmissionOrder(0)
{
	Reset(pixel_count);
}


void FragmentCompositing::Compositor::Reset(std::size_t pixel_count)
{
	PixelCount = pixel_count;
	NextSubmissionOrder = 0;
	Fragments.clear();
}


bool FragmentCompositing::Compositor::Add_Fragment(std::size_t pixel_index, int depth, std::uint32_t color, unsigned char opacity)
{
	if (pixel_index >= PixelCount || opacity > 100) {
		return(false);
	}

	if (opacity != 0) {
		FragmentRecord record;
		record.PixelIndex = pixel_index;
		record.SubmissionOrder = NextSubmissionOrder++;
		record.Value.Depth = depth;
		record.Value.Color = color;
		record.Value.Opacity = opacity;
		Fragments.push_back(record);
	}

	return(true);
}


bool FragmentCompositing::Compositor::Resolve(std::span<FragmentCompositing::CompositedPixel> output, BlendPolicy blend, void * context)
{
	if (output.size() != PixelCount || blend == nullptr) {
		return(false);
	}

	std::fill(output.begin(), output.end(), FragmentCompositing::CompositedPixel{ 0, 0 });

	std::sort(Fragments.begin(), Fragments.end(), [](FragmentRecord const & left, FragmentRecord const & right) {
		if (left.PixelIndex != right.PixelIndex) {
			return(left.PixelIndex < right.PixelIndex);
		}
		if (left.Value.Depth != right.Value.Depth) {
			return(left.Value.Depth < right.Value.Depth);
		}
		return(left.SubmissionOrder < right.SubmissionOrder);
	});

	std::size_t fragment_index = 0;
	while (fragment_index < Fragments.size()) {
		std::size_t pixel_index = Fragments[fragment_index].PixelIndex;
		FragmentCompositing::CompositedPixel result = { 0, 0 };

		do {
			result = blend(result, Fragments[fragment_index].Value, context);
			fragment_index++;
		} while (fragment_index < Fragments.size() && Fragments[fragment_index].PixelIndex == pixel_index);

		output[pixel_index] = result;
	}

	return(true);
}
