/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace VoxelTranslucency
{
	struct ParsedList {
		std::vector<unsigned char> Values;
		std::vector<std::string> InvalidValues;
	};

	ParsedList Parse_List(std::string_view value);
}
