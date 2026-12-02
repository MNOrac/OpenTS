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
	struct Fragment {
		int Depth;
		std::uint32_t Color;
		unsigned char Opacity;
	};


	struct CompositedPixel {
		std::uint32_t Color;
		unsigned char Opacity;
	};


	// The caller defines color encoding, blending, and accumulated opacity semantics.
	using BlendPolicy = CompositedPixel (*)(CompositedPixel const & behind, Fragment const & front, void * context);


	class Compositor {
		public:
			explicit Compositor(std::size_t pixel_count = 0);

			void Reset(std::size_t pixel_count);
			bool Add_Fragment(std::size_t pixel_index, int depth, std::uint32_t color, unsigned char opacity);
			// Lower depth values are farther; fragments at equal depth keep submission order.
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
