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

		private:
			struct FragmentRecord {
				std::size_t PixelIndex;
				std::size_t SubmissionOrder;
				Fragment Value;
			};

			std::size_t PixelCount;
			std::size_t NextSubmissionOrder;
			std::vector<FragmentRecord> Fragments;
	};
}
