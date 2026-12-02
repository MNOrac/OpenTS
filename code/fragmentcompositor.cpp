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


/// <summary>
/// Creates an empty compositor for a fixed number of output pixels.
/// </summary>
/// <param name="pixel_count">The number of valid pixel indices.</param>
FragmentCompositing::Compositor::Compositor(std::size_t pixel_count) :
	PixelCount(0),
	NextSubmissionOrder(0)
{
	Reset(pixel_count);
}


/// <summary>
/// Discards queued fragments and sets the valid pixel-index range.
/// </summary>
/// <param name="pixel_count">The number of pixels the next resolution will produce.</param>
void FragmentCompositing::Compositor::Reset(std::size_t pixel_count)
{
	PixelCount = pixel_count;
	NextSubmissionOrder = 0;
	Fragments.clear();
}


/// <summary>
/// Queues a fragment for one pixel when its index and opacity are valid.
/// Zero-opacity fragments are accepted but not stored.
/// </summary>
/// <param name="pixel_index">The output pixel this fragment covers.</param>
/// <param name="depth">The fragment depth; lower values are farther away.</param>
/// <param name="color">The caller-defined color value.</param>
/// <param name="opacity">The fragment opacity, from zero through 100.</param>
/// <returns>Returns false for an out-of-range pixel index or opacity.</returns>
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


/// <summary>
/// Resolves queued fragments into per-pixel colors by applying the caller's blend policy.
/// Fragments are processed far-to-near, with submission order breaking equal-depth ties.
/// </summary>
/// <param name="output">The output span, which must contain one entry per pixel.</param>
/// <param name="blend">The policy that combines a fragment with the accumulated pixel.</param>
/// <param name="context">Optional caller-owned state passed to the blend policy.</param>
/// <returns>Returns false when the output size is wrong or the blend policy is null.</returns>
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
