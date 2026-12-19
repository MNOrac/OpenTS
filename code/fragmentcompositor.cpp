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
#include <bit>


/// <summary>
/// Creates an empty compositor for a fixed number of output pixels.
/// </summary>
/// <param name="pixel_count">The number of valid pixel indices.</param>
FragmentCompositing::Compositor::Compositor(std::size_t pixel_count) :
	PixelCount(0)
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
	Fragments.clear();
	FirstFragments.resize(pixel_count);
	PixelHeads.assign(pixel_count, NO_FRAGMENT);
	PixelTails.resize(pixel_count);
	ActivePixels.assign(pixel_count / PIXELS_PER_WORD + (pixel_count % PIXELS_PER_WORD != 0), 0);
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
		if (PixelHeads[pixel_index] == NO_FRAGMENT) {
			FirstFragments[pixel_index] = { depth, color, opacity };
			PixelHeads[pixel_index] = INLINE_ONLY;
			ActivePixels[pixel_index / PIXELS_PER_WORD] |= std::uint64_t{ 1 } << (pixel_index % PIXELS_PER_WORD);
			return(true);
		}

		FragmentRecord record;
		record.Value.Depth = depth;
		record.Value.Color = color;
		record.Value.Opacity = opacity;
		record.Next = NO_FRAGMENT;
		Fragments.push_back(record);

		std::size_t const new_index = Fragments.size() - 1;
		if (PixelHeads[pixel_index] == INLINE_ONLY) {
			PixelHeads[pixel_index] = new_index;
			PixelTails[pixel_index] = new_index;
		} else if (Fragments[PixelTails[pixel_index]].Value.Depth <= depth) {
			Fragments[PixelTails[pixel_index]].Next = new_index;
			PixelTails[pixel_index] = new_index;
		} else {
			std::size_t * link = &PixelHeads[pixel_index];
			// Equal-depth fragments retain their submission order.
			while (*link != NO_FRAGMENT && Fragments[*link].Value.Depth <= depth) {
				link = &Fragments[*link].Next;
			}
			Fragments[new_index].Next = *link;
			*link = new_index;
		}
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
	return(Resolve_Active(output.size(), blend, context,
		[](std::size_t pixel_index, FragmentCompositing::CompositedPixel const & pixel, void * sink_context) {
			static_cast<FragmentCompositing::CompositedPixel *>(sink_context)[pixel_index] = pixel;
		}, output.data()));
}


/// <summary>
/// Reports occupied pixels in ascending index order without clearing the caller's output.
/// Fragments are processed far-to-near, with submission order breaking equal-depth ties.
/// </summary>
/// <returns>Returns false when the output size is wrong or either policy is null.</returns>
bool FragmentCompositing::Compositor::Resolve_Active(
	std::size_t output_size, BlendPolicy blend, void * blend_context, PixelSink sink, void * sink_context)
{
	if (output_size != PixelCount || blend == nullptr || sink == nullptr) {
		return(false);
	}

	for (std::size_t word_index = 0; word_index < ActivePixels.size(); word_index++) {
		std::uint64_t active = ActivePixels[word_index];
		while (active != 0) {
			std::size_t const pixel_index = word_index * PIXELS_PER_WORD + std::countr_zero(active);
			active &= active - 1;
			FragmentCompositing::CompositedPixel result = { 0, 0 };
			std::size_t index = PixelHeads[pixel_index];
			Fragment const & first = FirstFragments[pixel_index];
			if (index == INLINE_ONLY) {
				result = blend(result, first, blend_context);
			} else {
				// The inline fragment was submitted before equal-depth overflow fragments.
				while (index != NO_FRAGMENT && Fragments[index].Value.Depth < first.Depth) {
					result = blend(result, Fragments[index].Value, blend_context);
					index = Fragments[index].Next;
				}
				result = blend(result, first, blend_context);
				for (; index != NO_FRAGMENT; index = Fragments[index].Next) {
					result = blend(result, Fragments[index].Value, blend_context);
				}
			}
			sink(pixel_index, result, sink_context);
		}
	}

	return(true);
}
