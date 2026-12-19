/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace FragmentCompositing
{
	// A color value and opacity for one covered pixel. Lower depth values sort farther away.
	struct Fragment {
		int Depth;						// Lower values are farther away.
		std::uint32_t Color;				// Interpreted by the caller's blend policy.
		unsigned char Opacity;			// Percentage from zero through 100.
	};


	// The blended color and accumulated opacity for one pixel.
	struct CompositedPixel {
		std::uint32_t Color;				// Interpreted by the caller's blend policy.
		unsigned char Opacity;			// Caller-defined accumulated opacity or coverage.
	};


	// The caller defines color encoding, front-over-behind blending, and coverage semantics.
	using BlendPolicy = CompositedPixel (*)(CompositedPixel const & behind, Fragment const & front, void * context);
	using PixelSink = void (*)(std::size_t pixel_index, CompositedPixel const & pixel, void * context);


	// Collects fragments and resolves each pixel in far-to-near depth order.
	class Compositor {
		public:
			// Creates an empty compositor for the requested output size.
			explicit Compositor(std::size_t pixel_count = 0);

			// Discards queued fragments and sets the valid pixel-index range.
			void Reset(std::size_t pixel_count);

			// Queues a fragment; zero-opacity fragments are ignored.
			bool Add_Fragment(std::size_t pixel_index, int depth, std::uint32_t color, unsigned char opacity);

			// Resolves into an exactly sized output; equal-depth fragments keep submission order.
			bool Resolve(std::span<CompositedPixel> output, BlendPolicy blend, void * context);

			// Reports occupied pixels in index order without clearing the caller's output.
			bool Resolve_Active(std::size_t output_size, BlendPolicy blend, void * blend_context,
				PixelSink sink, void * sink_context);

		private:
			struct FragmentRecord {
				Fragment Value;
				std::size_t Next;
			};

			static constexpr std::size_t NO_FRAGMENT = static_cast<std::size_t>(-1);
			static constexpr std::size_t INLINE_ONLY = NO_FRAGMENT - 1;
			static constexpr std::size_t PIXELS_PER_WORD = 64;
			std::size_t PixelCount;
			std::vector<FragmentRecord> Fragments;
			std::vector<Fragment> FirstFragments;
			std::vector<std::size_t> PixelHeads;
			std::vector<std::size_t> PixelTails;
			std::vector<std::uint64_t> ActivePixels;
	};
}
