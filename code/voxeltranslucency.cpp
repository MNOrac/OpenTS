/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "voxeltranslucency.hh"

#include <charconv>
#include <cctype>


VoxelTranslucency::ParsedList VoxelTranslucency::Parse_List(std::string_view value)
{
	ParsedList result;
	std::size_t start = 0;

	while (start < value.size()) {
		std::size_t end = value.find(',', start);
		if (end == std::string_view::npos) {
			end = value.size();
		}

		std::string_view token = value.substr(start, end - start);
		std::string_view raw_token = token;
		while (!token.empty() && std::isspace(static_cast<unsigned char>(token.front()))) {
			token.remove_prefix(1);
		}
		while (!token.empty() && std::isspace(static_cast<unsigned char>(token.back()))) {
			token.remove_suffix(1);
		}

		int opacity = 100;
		auto parsed = std::from_chars(token.data(), token.data() + token.size(), opacity);
		if (token.empty() || parsed.ec != std::errc() || parsed.ptr != token.data() + token.size()
			|| (opacity != 0 && opacity != 25 && opacity != 50 && opacity != 75 && opacity != 100)) {
			result.Values.push_back(100);
			result.InvalidValues.emplace_back(raw_token);
		} else {
			result.Values.push_back(static_cast<unsigned char>(opacity));
		}

		if (end == value.size()) {
			break;
		}
		start = end + 1;
	}

	return(result);
}
