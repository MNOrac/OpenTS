/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Holds the six voxel drawers in voxlib.cpp to the output the assembly they replaced produced.
// The vectors in voxelgolden.h were recorded from that assembly before it was removed.
//
// These drawers were reached only through entries 16 to 31 of VoxelDrawFunctions, which the
// dispatch never indexed, so until that table was repointed none of this code had ever run and
// nothing would have noticed it drawing the wrong thing. Needs no game data.

#include <algorithm>
#include <cstring>
#include <climits>
#include <vector>

#include "voxdrsys.h"
#include "voxlib.h"
#include "fragmentcompositor.hh"
#include "rect.h"
#include "voxeltranslucency.hh"

#include "voxelgolden.h"

#include "doctest/doctest.h"

void __cdecl Draw_Voxel_Regular_Normals(VoxelFuncArgumentStruct * state);
void __cdecl Draw_Voxel_Regular_Normals_ZBuffer(VoxelFuncArgumentStruct * state);
void __cdecl Draw_Voxel_Reverse_Normals_ZBuffer(VoxelFuncArgumentStruct * state);
void __cdecl Draw_Voxel_Regular_Normals_ZBuffer_Lighting(VoxelFuncArgumentStruct * state);
void __cdecl Draw_Voxel_Reverse_Normals_ZBuffer_Lighting(VoxelFuncArgumentStruct * state);
void __cdecl Draw_Voxel_Regular_ZBuffer(VoxelFuncArgumentStruct * state);
void __cdecl Draw_Voxel_Reverse_ZBuffer(VoxelFuncArgumentStruct * state);
void __cdecl Draw_Voxel_Reverse_Normals(VoxelFuncArgumentStruct * state);
void __cdecl Draw_Voxel_Regular_Normals_Lighting(VoxelFuncArgumentStruct * state);
void __cdecl Draw_Voxel_Reverse_Normals_Lighting(VoxelFuncArgumentStruct * state);
void __cdecl Draw_Voxel_Regular(VoxelFuncArgumentStruct * state);
void __cdecl Draw_Voxel_Reverse(VoxelFuncArgumentStruct * state);

/*
 * Standing in for voxdrsys.cpp, which the harness does not build. The draw buffer is larger
 * than the engine's so that a drawer overrunning it is caught here rather than corrupting
 * whatever the engine happens to place next to it.
 */
extern "C" {
unsigned char VoxelDrawBuffer[262144];
unsigned char VoxelDrawOpacityBuffer[262144];
unsigned char VoxelDrawZBuffer[262144];
unsigned char VoxelCurrentOpacity = 100;
unsigned char VoxelPaletteTranslateTable[MAX_PALETTE_LOOKUP_ENTRIES][VOXEL_PALETTE_SIZE];
}

RGBStruct VoxelRGBColors[VOXEL_PALETTE_SIZE];

namespace VoxelDrawSystem {
	BOOL EnableLighting = 0;
	BOOL EnableZBuffer = 0;
}

Matrix3D::Matrix3D(float * const) {}
VoxelPaletteLibrary::VoxelPaletteLibrary(RGBStruct *, void *) {}
VoxelPaletteLibrary::~VoxelPaletteLibrary(void) {}
void VoxelPaletteLibrary::Calculate_Lookup_Table(float *, int) {}

namespace {

int const SPANMAX = 4096;
int const DATAMAX = 65536;

unsigned char StartOffsets[SPANMAX];
unsigned char EndOffsets[SPANMAX];
unsigned char VoxelData[DATAMAX];

unsigned int Seed = 0;

struct BlendTestContext {
	std::vector<std::uint32_t> DrawOrder;
};


/// <summary>
/// Records fragment order and blends test colors using their percentage opacity.
/// </summary>
/// <param name="behind">The color accumulated from farther fragments.</param>
/// <param name="front">The fragment currently being resolved.</param>
/// <param name="context">The test state that records draw order.</param>
/// <returns>The blended test color and accumulated opacity.</returns>
FragmentCompositing::CompositedPixel Blend_Test_Fragment(
	FragmentCompositing::CompositedPixel const & behind, FragmentCompositing::Fragment const & front, void * context)
{
	BlendTestContext * blend_context = static_cast<BlendTestContext *>(context);
	blend_context->DrawOrder.push_back(front.Color);

	std::uint64_t opacity = front.Opacity;
	std::uint64_t inverse_opacity = 100 - opacity;
	std::uint64_t behind_opacity = (std::uint64_t)behind.Opacity * inverse_opacity / 100;
	FragmentCompositing::CompositedPixel result;
	result.Opacity = (unsigned char)(opacity + behind_opacity);
	result.Color = result.Opacity == 0 ? 0 : (std::uint32_t)(
		((std::uint64_t)front.Color * opacity + (std::uint64_t)behind.Color * behind_opacity + result.Opacity / 2)
		/ result.Opacity);
	return(result);
}


unsigned int Next_Random(void)
{
	Seed = Seed * 1103515245u + 12345u;
	return(Seed >> 8);
}


unsigned long long Hash(unsigned char const * data, int size)
{
	unsigned long long hash = 1469598103934665603ULL;
	for (int i = 0; i < size; i++) {
		hash ^= (unsigned long long)data[i];
		hash *= 1099511628211ULL;
	}
	return(hash);
}

typedef void (* Drawer)(VoxelFuncArgumentStruct *);

Drawer const Drawers[6] = {
	Draw_Voxel_Regular_Normals,
	Draw_Voxel_Reverse_Normals,
	Draw_Voxel_Regular_Normals_Lighting,
	Draw_Voxel_Reverse_Normals_Lighting,
	Draw_Voxel_Regular,
	Draw_Voxel_Reverse
};

char const * const Names[6] = {
	"Draw_Voxel_Regular_Normals",
	"Draw_Voxel_Reverse_Normals",
	"Draw_Voxel_Regular_Normals_Lighting",
	"Draw_Voxel_Reverse_Normals_Lighting",
	"Draw_Voxel_Regular",
	"Draw_Voxel_Reverse"
};


/*
 * Must build byte for byte what the generator built.
 *
 * A column's spans have to account for exactly ZSize voxels between them, because the drawers
 * count down from ZSize and stop on zero; a column adding up to anything else takes the counter
 * past it and the walk runs away through the data. The column table holds 32 bit offsets and a
 * negative entry means an empty column. Each span ends with a repeat of its length, which the
 * forward drawers step over and the reverse drawers read first.
 */
void Build_Layer(unsigned int seed, int columns, int zsize, bool withnormals)
{
	Seed = seed;

	unsigned int * starts = (unsigned int *)StartOffsets;
	unsigned int * ends = (unsigned int *)EndOffsets;

	int at = 0;

	for (int i = 0; i < columns; i++) {

		if ((Next_Random() % 8) == 0) {
			starts[i] = UINT_MAX;
			ends[i] = UINT_MAX;
			continue;
		}

		starts[i] = (unsigned int)at;

		int remaining = zsize;

		while (remaining > 0) {
			int const skip = (int)(Next_Random() % (unsigned int)remaining);
			remaining -= skip;

			int const run = 1 + (int)(Next_Random() % (unsigned int)remaining);
			remaining -= run;

			VoxelData[at++] = (unsigned char)skip;
			VoxelData[at++] = (unsigned char)run;

			/*
			 * A voxel is a color and a normal for the drawers that shade, and a color
			 * on its own for the two that do not.
			 */
			for (int v = 0; v < run; v++) {
				VoxelData[at++] = (unsigned char)(1 + (Next_Random() % 254));

				if (withnormals) {
					VoxelData[at++] = (unsigned char)(Next_Random() % 244);
				}
			}

			VoxelData[at++] = (unsigned char)run;
		}

		ends[i] = (unsigned int)(at - 1);
	}

	for (int i = 0; i < 256 * 3; i++) {
		((unsigned char *)VoxelRGBColors)[i] = (unsigned char)(Next_Random() & 0xFF);
	}

	for (int i = 0; i < MAX_PALETTE_LOOKUP_ENTRIES; i++) {
		for (int j = 0; j < VOXEL_PALETTE_SIZE; j++) {
			VoxelPaletteTranslateTable[i][j] = (unsigned char)(Next_Random() & 0xFF);
		}
	}

	/*
	 * The shaded drawers pick a palette lookup row through this table, and the engine only
	 * ever puts a row number in it. Left zeroed it holds every voxel to row zero, which is
	 * the one case that would not tell a wrong lookup apart from a right one.
	 */
	for (int i = 0; i < VOXEL_PALETTE_SIZE; i++) {
		VoxelNormalTranslateTable[i] = (unsigned char)(Next_Random() % MAX_PALETTE_LOOKUP_ENTRIES);
	}
}


void Setup(VoxelFuncArgumentStruct & arg)
{
	std::memset(&arg, 0, sizeof(arg));

	arg.StartOffset = StartOffsets;
	arg.EndOffset = EndOffsets;
	arg.DataOffset = VoxelData;
	arg.StartIndex = 24;
	arg.StrideX = 1;
	arg.StrideY = 4;

	for (int i = 0; i < 4; i++) {
		arg.TransformMatrix[i].I = (short)(64 + i * 16);
		arg.TransformMatrix[i].J = (short)(48 + i * 8);
		arg.TransformMatrix[i].K = (short)(32 + i * 4);
	}

	arg.XSize = 4;
	arg.YSize = 4;
	arg.ZSize = 8;
}

}	// namespace


TEST_CASE("voxel drawing matches the recorded assembly")
{
	for (int i = 0; i < VoxelGoldenCaseCount; i++) {
		VoxelGoldenCase const & test = VoxelGoldenCases[i];

		Build_Layer(test.Seed, 64, 8, test.Which < 4);

		VoxelFuncArgumentStruct arg;
		std::memset(VoxelDrawBuffer, 0, sizeof(VoxelDrawBuffer));
		std::memset(VoxelDrawOpacityBuffer, 0, sizeof(VoxelDrawOpacityBuffer));
		VoxelCurrentOpacity = (unsigned char)(25 + test.Which * 10);
		Setup(arg);

		Drawers[test.Which](&arg);

		unsigned long long const hash = Hash(VoxelDrawBuffer, sizeof(VoxelDrawBuffer));
		bool found_pixel = false;
		bool opacity_matches = true;
		for (unsigned int pixel = 0; pixel < sizeof(VoxelDrawBuffer); pixel++) {
			if (VoxelDrawBuffer[pixel] != 0) {
				found_pixel = true;
				if (VoxelDrawOpacityBuffer[pixel] != VoxelCurrentOpacity) {
					opacity_matches = false;
				}
			}
		}

		INFO(Names[test.Which], " seed ", test.Seed);
		CHECK(hash == test.Hash);
		CHECK(found_pixel);
		CHECK(opacity_matches);
	}

}


TEST_CASE("voxel depth buffer preserves zero-depth surface pixels")
{
	Build_Layer(0x5EEDu, 64, 8, true);

	VoxelFuncArgumentStruct arg;
	Setup(arg);
	for (int i = 0; i < 4; i++) {
		arg.TransformMatrix[i].K = 0;
	}

	std::memset(VoxelDrawBuffer, 0, sizeof(VoxelDrawBuffer));
	std::memset(VoxelDrawOpacityBuffer, 0, sizeof(VoxelDrawOpacityBuffer));
	std::memset(VoxelDrawZBuffer, 0, sizeof(VoxelDrawZBuffer));
	VoxelCurrentOpacity = 50;

	Draw_Voxel_Regular_Normals_ZBuffer(&arg);

	bool found_pixel = false;
	for (unsigned int pixel = 0; pixel < sizeof(VoxelDrawBuffer); pixel++) {
		if (VoxelDrawBuffer[pixel] != 0) {
			found_pixel = true;
			CHECK(VoxelDrawOpacityBuffer[pixel] == 50);
		}
	}
	CHECK(found_pixel);
}


TEST_CASE("lit voxel depth test preserves empty and equal-depth pixel behavior")
{
	unsigned int starts[] = { 0 };
	unsigned char data[] = { 0, 1, 27, 7, 1 };
	VoxelFuncArgumentStruct base = {};
	for (int index = 0; index < 4; index++) {
		base.TransformMatrix[index] = Vector3i16(0, 0, 0);
	}
	base.StartOffset = reinterpret_cast<unsigned char *>(starts);
	base.DataOffset = data;
	base.XSize = 1;
	base.YSize = 1;
	base.ZSize = 1;
	base.TransformMatrix[0].I = 100 * 256;
	base.TransformMatrix[0].J = 100 * 256;
	VoxelNormalTranslateTable[7] = 0;
	VoxelPaletteTranslateTable[0][27] = 42;
	VoxelCurrentOpacity = 50;
	unsigned int const pixel = 100 * VOXEL_BITMAP_WIDTH + 100;

	auto draw = [&](unsigned short depth) {
		VoxelFuncArgumentStruct state = base;
		state.TransformMatrix[0].K = depth * 256;
		Draw_Voxel_Regular_Normals_ZBuffer_Lighting(&state);
	};
	auto prepare = [&](unsigned char color, unsigned char depth) {
		std::memset(VoxelDrawBuffer, 0, sizeof(VoxelDrawBuffer));
		std::memset(VoxelDrawOpacityBuffer, 0, sizeof(VoxelDrawOpacityBuffer));
		std::memset(VoxelDrawZBuffer, 0, sizeof(VoxelDrawZBuffer));
		VoxelDrawBuffer[pixel] = color;
		VoxelDrawBuffer[pixel + 1] = 9;
		VoxelDrawOpacityBuffer[pixel + 1] = 75;
		VoxelDrawZBuffer[pixel] = depth;
		VoxelDrawZBuffer[pixel + 1] = 255;
	};

	prepare(0, 200);
	draw(0);
	CHECK(VoxelDrawBuffer[pixel] == 42);
	CHECK(VoxelDrawZBuffer[pixel] == 0);
	CHECK(VoxelDrawBuffer[pixel + 1] == 42);
	CHECK(VoxelDrawZBuffer[pixel + 1] == 0);

	prepare(8, 100);
	draw(100);
	CHECK(VoxelDrawBuffer[pixel] == 8);
	CHECK(VoxelDrawBuffer[pixel + 1] == 9);
	CHECK(VoxelDrawOpacityBuffer[pixel + 1] == 75);
	CHECK(VoxelDrawZBuffer[pixel + 1] == 255);

	draw(101);
	CHECK(VoxelDrawBuffer[pixel] == 42);
	CHECK(VoxelDrawBuffer[pixel + 1] == 42);
	CHECK(VoxelDrawOpacityBuffer[pixel + 1] == 50);
	CHECK(VoxelDrawZBuffer[pixel + 1] == 101);

	prepare(0, 0);
	VoxelPaletteTranslateTable[0][27] = 0;
	draw(120);
	VoxelPaletteTranslateTable[0][27] = 42;
	draw(1);
	CHECK(VoxelDrawBuffer[pixel] == 42);
	CHECK(VoxelDrawZBuffer[pixel] == 1);
}


TEST_CASE("lit voxel drawing advances wrapped projection steps through a run")
{
	unsigned int starts[] = { 0 };
	unsigned char data[] = { 0, 4, 27, 7, 28, 7, 29, 7, 30, 7, 4 };
	VoxelFuncArgumentStruct state = {};
	for (int index = 0; index < 4; index++) {
		state.TransformMatrix[index] = Vector3i16(0, 0, 0);
	}
	state.StartOffset = reinterpret_cast<unsigned char *>(starts);
	state.DataOffset = data;
	state.XSize = 1;
	state.YSize = 1;
	state.ZSize = 4;
	state.TransformMatrix[0] = Vector3i16(65200, 400, 65050);
	state.TransformMatrix[3] = Vector3i16(300, static_cast<unsigned short>(-200), 300);
	VoxelNormalTranslateTable[7] = 0;
	for (int index = 0; index < 4; index++) {
		VoxelPaletteTranslateTable[0][27 + index] = static_cast<unsigned char>(11 + index);
	}
	std::memset(VoxelDrawBuffer, 0, sizeof(VoxelDrawBuffer));
	std::memset(VoxelDrawOpacityBuffer, 0, sizeof(VoxelDrawOpacityBuffer));
	std::memset(VoxelDrawZBuffer, 0, sizeof(VoxelDrawZBuffer));
	VoxelCurrentOpacity = 50;

	Draw_Voxel_Regular_Normals_ZBuffer_Lighting(&state);

	unsigned int const pixels[] = { 510, 255, 1, 65282 };
	unsigned char const depths[] = { 254, 255, 0, 1 };
	for (int index = 0; index < 4; index++) {
		for (unsigned int pixel : { pixels[index], pixels[index] + 1 }) {
			CHECK(VoxelDrawBuffer[pixel] == 11 + index);
			CHECK(VoxelDrawOpacityBuffer[pixel] == 50);
			CHECK(VoxelDrawZBuffer[pixel] == depths[index]);
		}
	}
}


TEST_CASE("lit voxel drawing preserves section strides and final start index")
{
	unsigned int starts[] = { 0, 5, 10, 15 };
	unsigned char data[] = {
		0, 1, 10, 7, 1, 0, 1, 11, 7, 1,
		0, 1, 12, 7, 1, 0, 1, 13, 7, 1
	};
	VoxelFuncArgumentStruct state = {};
	for (int index = 0; index < 4; index++) {
		state.TransformMatrix[index] = Vector3i16(0, 0, 0);
	}
	state.StartOffset = reinterpret_cast<unsigned char *>(starts);
	state.DataOffset = data;
	state.StartIndex = 3;
	state.StrideX = -1;
	state.StrideY = -2;
	state.XSize = 2;
	state.YSize = 2;
	state.ZSize = 1;
	state.TransformMatrix[0] = Vector3i16(100 * 256, 100 * 256, 100 * 256);
	state.TransformMatrix[1].I = 2 * 256;
	state.TransformMatrix[2].J = 2 * 256;
	VoxelNormalTranslateTable[7] = 0;
	for (int color = 10; color <= 13; color++) {
		VoxelPaletteTranslateTable[0][color] = static_cast<unsigned char>(color);
	}
	std::memset(VoxelDrawBuffer, 0, sizeof(VoxelDrawBuffer));
	std::memset(VoxelDrawOpacityBuffer, 0, sizeof(VoxelDrawOpacityBuffer));
	std::memset(VoxelDrawZBuffer, 0, sizeof(VoxelDrawZBuffer));

	Draw_Voxel_Regular_Normals_ZBuffer_Lighting(&state);

	CHECK(state.StartIndex == -1);
	CHECK(VoxelDrawBuffer[100 * VOXEL_BITMAP_WIDTH + 100] == 13);
	CHECK(VoxelDrawBuffer[100 * VOXEL_BITMAP_WIDTH + 102] == 12);
	CHECK(VoxelDrawBuffer[102 * VOXEL_BITMAP_WIDTH + 100] == 11);
	CHECK(VoxelDrawBuffer[102 * VOXEL_BITMAP_WIDTH + 102] == 10);

	state.StartIndex = 5;
	state.XSize = 0;
	state.YSize = 3;
	Draw_Voxel_Regular_Normals_ZBuffer_Lighting(&state);
	CHECK(state.StartIndex == -1);
	state.StartIndex = 5;
	state.YSize = 0;
	Draw_Voxel_Regular_Normals_ZBuffer_Lighting(&state);
	CHECK(state.StartIndex == 5);
}


TEST_CASE("voxel raster bounds contain depth-buffered writes")
{
	Drawer const drawers[] = {
		Draw_Voxel_Regular_Normals_ZBuffer,
		Draw_Voxel_Reverse_Normals_ZBuffer,
		Draw_Voxel_Regular_Normals_ZBuffer_Lighting,
		Draw_Voxel_Reverse_Normals_ZBuffer_Lighting,
		Draw_Voxel_Regular_ZBuffer,
		Draw_Voxel_Reverse_ZBuffer
	};
	unsigned short const origins[][2] = {
		{ 128 * 256, 128 * 256 },
		{ 65500, 128 * 256 },
		{ 100, 128 * 256 },
		{ 255 * 256, 250 * 256 }
	};

	for (int drawer = 0; drawer < 6; drawer++) {
		for (int placement = 0; placement < 4; placement++) {
			Build_Layer(0x5EEDu + drawer, 64, 8, drawer < 4);
			VoxelFuncArgumentStruct arg;
			Setup(arg);
			arg.TransformMatrix[0].I = origins[placement][0];
			arg.TransformMatrix[0].J = origins[placement][1];
			arg.TransformMatrix[0].K = 120 * 256;
			arg.TransformMatrix[1].I = 300;
			arg.TransformMatrix[1].J = 100;
			arg.TransformMatrix[2].I = static_cast<unsigned short>(-200);
			arg.TransformMatrix[2].J = 300;
			arg.TransformMatrix[3].I = 200;
			arg.TransformMatrix[3].J = static_cast<unsigned short>(-100);
			arg.TransformMatrix[1].K = 0;
			arg.TransformMatrix[2].K = 0;
			arg.TransformMatrix[3].K = 0;

			Rect const bounds = Voxel_Raster_Bounds(arg);
			if (placement == 0) {
				CHECK(bounds.Width < 16);
				CHECK(bounds.Height < 16);
			}
			std::memset(VoxelDrawBuffer, 0, sizeof(VoxelDrawBuffer));
			std::memset(VoxelDrawOpacityBuffer, 0, sizeof(VoxelDrawOpacityBuffer));
			std::memset(VoxelDrawZBuffer, 0, sizeof(VoxelDrawZBuffer));
			VoxelCurrentOpacity = 50;
			drawers[drawer](&arg);

			bool found_pixel = false;
			for (int pixel = 0; pixel < VOXEL_BITMAP_WIDTH * VOXEL_BITMAP_HEIGHT; pixel++) {
				if (VoxelDrawZBuffer[pixel] != 0) {
					found_pixel = true;
					int const x = pixel % VOXEL_BITMAP_WIDTH;
					int const y = pixel / VOXEL_BITMAP_WIDTH;
					INFO("drawer ", drawer, ", placement ", placement, ", pixel ", x, ",", y);
					CHECK(x >= bounds.X);
					CHECK(x < bounds.X + bounds.Width);
					CHECK(y >= bounds.Y);
					CHECK(y < bounds.Y + bounds.Height);
				}
			}
			CHECK(found_pixel);
		}
	}
}


TEST_CASE("bounded voxel fragment collection matches full-buffer collection")
{
	constexpr int pixel_count = VOXEL_BITMAP_WIDTH * VOXEL_BITMAP_HEIGHT;
	Drawer const drawers[] = {
		Draw_Voxel_Regular_Normals_ZBuffer,
		Draw_Voxel_Reverse_Normals_ZBuffer_Lighting,
		Draw_Voxel_Regular_ZBuffer,
		Draw_Voxel_Reverse_ZBuffer
	};
	unsigned char const section_opacity[] = { 50, 25, 0, 100 };
	unsigned short const origin_x[] = { 128 * 256, 128 * 256, 65500, 255 * 256 };
	unsigned short const origin_y[] = { 128 * 256, 128 * 256, 128 * 256, 125 * 256 };

	struct Result {
		std::vector<FragmentCompositing::CompositedPixel> Pixels;
		std::vector<unsigned char> Colors;
		std::vector<unsigned char> Opacities;
		std::vector<unsigned char> Depths;
	};

	auto render = [&](bool bounded) {
		FragmentCompositing::Compositor compositor(pixel_count);
		std::memset(VoxelDrawBuffer, 0, sizeof(VoxelDrawBuffer));
		std::memset(VoxelDrawOpacityBuffer, 0, sizeof(VoxelDrawOpacityBuffer));
		std::memset(VoxelDrawZBuffer, 0, sizeof(VoxelDrawZBuffer));

		for (int section = 0; section < 4; section++) {
			if (!bounded) {
				std::memset(VoxelDrawBuffer, 0, pixel_count);
				std::memset(VoxelDrawOpacityBuffer, 0, pixel_count);
				std::memset(VoxelDrawZBuffer, 0, pixel_count);
			}
			Build_Layer(0x5EEDu + section, 64, 8, section < 2);
			VoxelFuncArgumentStruct arg;
			Setup(arg);
			arg.TransformMatrix[0].I = origin_x[section];
			arg.TransformMatrix[0].J = origin_y[section];
			arg.TransformMatrix[0].K = (100 + section * 10) * 256;
			arg.TransformMatrix[1].I = 300;
			arg.TransformMatrix[1].J = 100;
			arg.TransformMatrix[2].I = static_cast<unsigned short>(-200);
			arg.TransformMatrix[2].J = 300;
			arg.TransformMatrix[3].I = 200;
			arg.TransformMatrix[3].J = static_cast<unsigned short>(-100);
			arg.TransformMatrix[1].K = 0;
			arg.TransformMatrix[2].K = 0;
			arg.TransformMatrix[3].K = 0;
			Rect const bounds = Voxel_Raster_Bounds(arg);
			VoxelCurrentOpacity = section_opacity[section];
			drawers[section](&arg);

			if (bounded) {
				VoxelTranslucency::Collect_Section_Fragments(
					compositor, VoxelDrawBuffer, VoxelDrawOpacityBuffer, VoxelDrawZBuffer,
					VOXEL_BITMAP_WIDTH, bounds, section != 3);
			} else {
				for (int pixel = 0; pixel < pixel_count; pixel++) {
					if (VoxelDrawBuffer[pixel] != 0 && VoxelDrawOpacityBuffer[pixel] != 0) {
						CHECK(compositor.Add_Fragment(
							pixel, VoxelDrawZBuffer[pixel], VoxelDrawBuffer[pixel], VoxelDrawOpacityBuffer[pixel]));
					}
				}
			}
		}

		Result result;
		result.Pixels.resize(pixel_count);
		result.Colors.assign(VoxelDrawBuffer, VoxelDrawBuffer + pixel_count);
		result.Opacities.assign(VoxelDrawOpacityBuffer, VoxelDrawOpacityBuffer + pixel_count);
		result.Depths.assign(VoxelDrawZBuffer, VoxelDrawZBuffer + pixel_count);
		BlendTestContext context;
		CHECK(compositor.Resolve(result.Pixels, Blend_Test_Fragment, &context));
		return(result);
	};

	Result const expected = render(false);
	Result const actual = render(true);
	CHECK(actual.Colors == expected.Colors);
	CHECK(actual.Opacities == expected.Opacities);
	CHECK(actual.Depths == expected.Depths);
	for (int pixel = 0; pixel < pixel_count; pixel++) {
		CHECK(actual.Pixels[pixel].Color == expected.Pixels[pixel].Color);
		CHECK(actual.Pixels[pixel].Opacity == expected.Pixels[pixel].Opacity);
	}
}


TEST_CASE("voxel section translucency list accepts the supported presets")
{
	VoxelTranslucency::ParsedList parsed = VoxelTranslucency::Parse_List("0, 25,50, 75,100");

	REQUIRE(parsed.Values.size() == 5);
	CHECK(parsed.Values[0] == 100);
	CHECK(parsed.Values[1] == 75);
	CHECK(parsed.Values[2] == 50);
	CHECK(parsed.Values[3] == 25);
	CHECK(parsed.Values[4] == 0);
	CHECK(parsed.InvalidValues.empty());
}


TEST_CASE("invalid voxel section translucency entries default to opaque")
{
	VoxelTranslucency::ParsedList parsed = VoxelTranslucency::Parse_List("25, bad,125,,50");

	REQUIRE(parsed.Values.size() == 5);
	CHECK(parsed.Values[0] == 75);
	CHECK(parsed.Values[1] == 100);
	CHECK(parsed.Values[2] == 100);
	CHECK(parsed.Values[3] == 100);
	CHECK(parsed.Values[4] == 50);
	CHECK(parsed.InvalidValues.size() == 3);
}


TEST_CASE("voxel opacity selects the matching translucency preset")
{
	CHECK(VoxelTranslucency::Select_Blit_Translucency(1) == 75);
	CHECK(VoxelTranslucency::Select_Blit_Translucency(37) == 75);
	CHECK(VoxelTranslucency::Select_Blit_Translucency(38) == 50);
	CHECK(VoxelTranslucency::Select_Blit_Translucency(62) == 50);
	CHECK(VoxelTranslucency::Select_Blit_Translucency(63) == 25);
	CHECK(VoxelTranslucency::Select_Blit_Translucency(87) == 25);
	CHECK(VoxelTranslucency::Select_Blit_Translucency(88) == 0);
	CHECK(VoxelTranslucency::Select_Blit_Translucency(100) == 0);
}


TEST_CASE("voxel section fragments blend palette colors and retain coverage")
{
	RGBStruct palette[VOXEL_PALETTE_SIZE] = {};
	palette[1].Red = 0;
	palette[1].Green = 0;
	palette[1].Blue = 0;
	palette[2].Red = 255;
	palette[2].Green = 255;
	palette[2].Blue = 255;
	palette[3].Red = 128;
	palette[3].Green = 128;
	palette[3].Blue = 128;

	std::vector<unsigned char> color_lookup(VoxelTranslucency::PALETTE_COLOR_LOOKUP_SIZE);
	VoxelTranslucency::Build_Palette_Color_Lookup(palette, color_lookup.data());
	unsigned char index_lookup[VOXEL_PALETTE_SIZE];
	VoxelTranslucency::Build_Palette_Index_Lookup(palette, color_lookup.data(), index_lookup);
	VoxelTranslucency::PaletteBlendContext context = { palette, color_lookup.data(), index_lookup };

	FragmentCompositing::CompositedPixel behind = { 1, 100 };
	FragmentCompositing::Fragment front = { 10, 2, 50 };
	FragmentCompositing::CompositedPixel blended =
		VoxelTranslucency::Blend_Palette_Fragment(behind, front, &context);
	CHECK(blended.Color == 3);
	CHECK(blended.Opacity == 100);

	behind = { 0, 0 };
	front = { 10, 2, 25 };
	blended = VoxelTranslucency::Blend_Palette_Fragment(behind, front, &context);
	CHECK(blended.Color == 2);
	CHECK(blended.Opacity == 25);
}


TEST_CASE("first voxel section fragment uses the palette lookup")
{
	RGBStruct palette[VOXEL_PALETTE_SIZE] = {};
	std::vector<unsigned char> color_lookup(VoxelTranslucency::PALETTE_COLOR_LOOKUP_SIZE, 1);
	unsigned char index_lookup[VOXEL_PALETTE_SIZE];
	VoxelTranslucency::Build_Palette_Index_Lookup(palette, color_lookup.data(), index_lookup);
	VoxelTranslucency::PaletteBlendContext context = { palette, color_lookup.data(), index_lookup };
	FragmentCompositing::CompositedPixel behind = { 7, 0 };

	for (unsigned char opacity : { 25, 100 }) {
		FragmentCompositing::Fragment front = { 10, 31, opacity };
		FragmentCompositing::CompositedPixel blended =
			VoxelTranslucency::Blend_Palette_Fragment(behind, front, &context);
		CHECK(blended.Color == 1);
		CHECK(blended.Opacity == opacity);
	}

	FragmentCompositing::Fragment transparent = { 10, 31, 0 };
	FragmentCompositing::CompositedPixel empty =
		VoxelTranslucency::Blend_Palette_Fragment(behind, transparent, &context);
	CHECK(empty.Color == 0);
	CHECK(empty.Opacity == 0);
}


TEST_CASE("uncovered and opaque fragments keep the quantized palette result")
{
	RGBStruct palette[VOXEL_PALETTE_SIZE] = {};
	for (int index = 0; index < VOXEL_PALETTE_SIZE; index++) {
		palette[index].Red = static_cast<unsigned char>(index * 13);
		palette[index].Green = static_cast<unsigned char>(index * 71);
		palette[index].Blue = static_cast<unsigned char>(index * 31);
	}
	std::vector<unsigned char> color_lookup(VoxelTranslucency::PALETTE_COLOR_LOOKUP_SIZE);
	for (std::size_t index = 0; index < color_lookup.size(); index++) {
		color_lookup[index] = static_cast<unsigned char>(1 + index % 255);
	}
	unsigned char index_lookup[VOXEL_PALETTE_SIZE];
	VoxelTranslucency::Build_Palette_Index_Lookup(palette, color_lookup.data(), index_lookup);
	VoxelTranslucency::PaletteBlendContext context = { palette, color_lookup.data(), index_lookup };

	for (int color = 0; color < VOXEL_PALETTE_SIZE; color++) {
		RGBStruct const & rgb = palette[color];
		unsigned int const lookup_index = ((rgb.Red >> 3) << 10) | ((rgb.Green >> 3) << 5) | (rgb.Blue >> 3);
		unsigned char const expected = color_lookup[lookup_index];
		for (int opacity = 1; opacity <= 100; opacity++) {
			FragmentCompositing::CompositedPixel const uncovered = VoxelTranslucency::Blend_Palette_Fragment(
				{ 7, 0 }, { 0, static_cast<std::uint32_t>(color), static_cast<unsigned char>(opacity) }, &context);
			CHECK(uncovered.Color == expected);
			CHECK(uncovered.Opacity == opacity);

			FragmentCompositing::CompositedPixel const opaque = VoxelTranslucency::Blend_Palette_Fragment(
				{ 7, static_cast<unsigned char>(opacity) }, { 0, static_cast<std::uint32_t>(color), 100 }, &context);
			CHECK(opaque.Color == expected);
			CHECK(opaque.Opacity == 100);
		}
	}
}


TEST_CASE("voxel palette index lookup is rebuilt for palette and lookup changes")
{
	RGBStruct palette[VOXEL_PALETTE_SIZE] = {};
	std::vector<unsigned char> color_lookup(VoxelTranslucency::PALETTE_COLOR_LOOKUP_SIZE, 1);
	color_lookup[31 << 10] = 2;
	unsigned char index_lookup[VOXEL_PALETTE_SIZE];
	VoxelTranslucency::PaletteBlendContext context = { palette, color_lookup.data(), index_lookup };

	VoxelTranslucency::Build_Palette_Index_Lookup(palette, color_lookup.data(), index_lookup);
	CHECK(VoxelTranslucency::Blend_Palette_Fragment({ 0, 0 }, { 0, 31, 50 }, &context).Color == 1);

	palette[31].Red = 255;
	VoxelTranslucency::Build_Palette_Index_Lookup(palette, color_lookup.data(), index_lookup);
	CHECK(VoxelTranslucency::Blend_Palette_Fragment({ 0, 0 }, { 0, 31, 50 }, &context).Color == 2);

	color_lookup[31 << 10] = 3;
	VoxelTranslucency::Build_Palette_Index_Lookup(palette, color_lookup.data(), index_lookup);
	CHECK(VoxelTranslucency::Blend_Palette_Fragment({ 1, 50 }, { 0, 31, 100 }, &context).Color == 3);
}


TEST_CASE("single voxel section pixels match compositor output")
{
	unsigned char const input_colors[] = { 0, 4, 7, 0, 31 };
	unsigned char const input_opacities[] = { 50, 0, 25, 0, 100 };
	unsigned char colors[sizeof(input_colors)];
	unsigned char opacities[sizeof(input_opacities)];
	std::memcpy(colors, input_colors, sizeof(colors));
	std::memcpy(opacities, input_opacities, sizeof(opacities));
	RGBStruct palette[VOXEL_PALETTE_SIZE] = {};
	std::vector<unsigned char> color_lookup(VoxelTranslucency::PALETTE_COLOR_LOOKUP_SIZE, 1);
	unsigned char index_lookup[VOXEL_PALETTE_SIZE];
	VoxelTranslucency::Build_Palette_Index_Lookup(palette, color_lookup.data(), index_lookup);
	VoxelTranslucency::PaletteBlendContext context = { palette, color_lookup.data(), index_lookup };

	FragmentCompositing::Compositor compositor(sizeof(colors));
	FragmentCompositing::CompositedPixel expected[sizeof(colors)];
	for (std::size_t pixel = 0; pixel < sizeof(colors); pixel++) {
		if (input_colors[pixel] != 0 && input_opacities[pixel] != 0) {
			REQUIRE(compositor.Add_Fragment(pixel, 10, input_colors[pixel], input_opacities[pixel]));
		}
	}
	REQUIRE(compositor.Resolve(expected, VoxelTranslucency::Blend_Palette_Fragment, &context));

	VoxelTranslucency::Resolve_Single_Section_Pixels(colors, opacities, sizeof(colors), context);
	for (std::size_t pixel = 0; pixel < sizeof(colors); pixel++) {
		CHECK(colors[pixel] == expected[pixel].Color);
		CHECK(opacities[pixel] == expected[pixel].Opacity);
	}
}


TEST_CASE("voxel section fragments resolve directly into cleared output buffers")
{
	constexpr std::size_t pixel_count = 130;
	RGBStruct palette[VOXEL_PALETTE_SIZE] = {};
	for (int index = 0; index < VOXEL_PALETTE_SIZE; index++) {
		palette[index].Red = static_cast<unsigned char>(index * 13);
		palette[index].Green = static_cast<unsigned char>(index * 71);
		palette[index].Blue = static_cast<unsigned char>(index * 31);
	}
	std::vector<unsigned char> lookup(VoxelTranslucency::PALETTE_COLOR_LOOKUP_SIZE);
	for (std::size_t index = 0; index < lookup.size(); index++) {
		lookup[index] = static_cast<unsigned char>(1 + index % 255);
	}
	unsigned char index_lookup[VOXEL_PALETTE_SIZE];
	VoxelTranslucency::Build_Palette_Index_Lookup(palette, lookup.data(), index_lookup);
	VoxelTranslucency::PaletteBlendContext context = { palette, lookup.data(), index_lookup };
	FragmentCompositing::Compositor compositor(pixel_count);
	std::vector<FragmentCompositing::CompositedPixel> expected(pixel_count);
	std::vector<unsigned char> colors(pixel_count, 99);
	std::vector<unsigned char> opacities(pixel_count, 99);

	REQUIRE(compositor.Add_Fragment(129, 10, 31, 50));
	REQUIRE(compositor.Add_Fragment(64, 10, 70, 25));
	REQUIRE(compositor.Add_Fragment(64, 0, 20, 100));
	REQUIRE(compositor.Add_Fragment(63, 10, 12, 100));
	REQUIRE(compositor.Add_Fragment(0, 10, 7, 0));
	REQUIRE(compositor.Resolve(expected, VoxelTranslucency::Blend_Palette_Fragment, &context));
	REQUIRE(VoxelTranslucency::Resolve_Section_Fragments(
		compositor, colors.data(), opacities.data(), pixel_count, context));
	for (std::size_t pixel = 0; pixel < pixel_count; pixel++) {
		CHECK(colors[pixel] == expected[pixel].Color);
		CHECK(opacities[pixel] == expected[pixel].Opacity);
	}

	compositor.Reset(pixel_count);
	REQUIRE(compositor.Add_Fragment(1, 0, 11, 50));
	REQUIRE(compositor.Resolve(expected, VoxelTranslucency::Blend_Palette_Fragment, &context));
	REQUIRE(VoxelTranslucency::Resolve_Section_Fragments(
		compositor, colors.data(), opacities.data(), pixel_count, context));
	for (std::size_t pixel = 0; pixel < pixel_count; pixel++) {
		CHECK(colors[pixel] == expected[pixel].Color);
		CHECK(opacities[pixel] == expected[pixel].Opacity);
	}
}


TEST_CASE("voxel section blending uses the house remap palette")
{
	RGBStruct palette[VOXEL_PALETTE_SIZE] = {};
	palette[16].Red = 255;
	palette[31].Red = 255;
	palette[50].Green = 255;

	RGBStruct house_remap[16] = {};
	for (int index = 0; index < 16; index++) {
		house_remap[index].Blue = static_cast<unsigned char>(index * 17);
	}

	RGBStruct house_palette[VOXEL_PALETTE_SIZE] = {};
	VoxelTranslucency::Build_Palette_With_Remap(palette, house_remap, 16, 31, house_palette);

	std::vector<unsigned char> color_lookup(VoxelTranslucency::PALETTE_COLOR_LOOKUP_SIZE);
	VoxelTranslucency::Build_Palette_Color_Lookup(house_palette, color_lookup.data());
	unsigned char index_lookup[VOXEL_PALETTE_SIZE];
	VoxelTranslucency::Build_Palette_Index_Lookup(house_palette, color_lookup.data(), index_lookup);
	VoxelTranslucency::PaletteBlendContext context = { house_palette, color_lookup.data(), index_lookup };

	FragmentCompositing::CompositedPixel behind = { 1, 100 };
	FragmentCompositing::Fragment front = { 10, 31, 50 };
	FragmentCompositing::CompositedPixel blended =
		VoxelTranslucency::Blend_Palette_Fragment(behind, front, &context);

	CHECK(blended.Color >= 16);
	CHECK(blended.Color <= 31);
	CHECK(house_palette[blended.Color].Blue > house_palette[blended.Color].Red);
	CHECK(blended.Opacity == 100);
}


TEST_CASE("fragment compositor blends fragments far-to-near with stable depth ties")
{
	FragmentCompositing::Compositor compositor(3);
	BlendTestContext context;
	FragmentCompositing::CompositedPixel output[3];

	REQUIRE(compositor.Add_Fragment(0, 0, 200, 100));
	REQUIRE(compositor.Add_Fragment(0, 10, 100, 50));
	REQUIRE(compositor.Add_Fragment(0, 20, 10, 0));
	REQUIRE(compositor.Add_Fragment(1, 10, 20, 100));
	REQUIRE(compositor.Add_Fragment(1, 10, 30, 100));
	REQUIRE(compositor.Add_Fragment(2, 0, 80, 25));
	REQUIRE(compositor.Resolve(output, Blend_Test_Fragment, &context));

	REQUIRE(context.DrawOrder.size() == 5);
	CHECK(context.DrawOrder[0] == 200);
	CHECK(context.DrawOrder[1] == 100);
	CHECK(context.DrawOrder[2] == 20);
	CHECK(context.DrawOrder[3] == 30);
	CHECK(context.DrawOrder[4] == 80);
	CHECK(output[0].Color == 150);
	CHECK(output[0].Opacity == 100);
	CHECK(output[1].Color == 30);
	CHECK(output[1].Opacity == 100);
	CHECK(output[2].Color == 80);
	CHECK(output[2].Opacity == 25);
}


TEST_CASE("fragment compositor groups preserve global ordering across resolves and resets")
{
	struct SubmittedFragment {
		std::size_t Pixel;
		FragmentCompositing::Fragment Value;
	};
	FragmentCompositing::Compositor compositor(37);
	std::vector<SubmittedFragment> submitted;
	std::vector<FragmentCompositing::CompositedPixel> actual(37);

	auto submit = [&](std::size_t pixel, int depth, std::uint32_t color, unsigned char opacity) {
		REQUIRE(compositor.Add_Fragment(pixel, depth, color, opacity));
		if (opacity != 0) {
			submitted.push_back({ pixel, { depth, color, opacity } });
		}
	};
	auto verify = [&]() {
		std::vector<SubmittedFragment> ordered = submitted;
		std::stable_sort(ordered.begin(), ordered.end(), [](SubmittedFragment const & left, SubmittedFragment const & right) {
			return(left.Pixel != right.Pixel ? left.Pixel < right.Pixel : left.Value.Depth < right.Value.Depth);
		});

		std::vector<FragmentCompositing::CompositedPixel> expected(actual.size(), { 0, 0 });
		BlendTestContext expected_context;
		for (SubmittedFragment const & fragment : ordered) {
			expected[fragment.Pixel] = Blend_Test_Fragment(expected[fragment.Pixel], fragment.Value, &expected_context);
		}

		BlendTestContext actual_context;
		REQUIRE(compositor.Resolve(actual, Blend_Test_Fragment, &actual_context));
		CHECK(actual_context.DrawOrder == expected_context.DrawOrder);
		for (std::size_t pixel = 0; pixel < actual.size(); pixel++) {
			CHECK(actual[pixel].Color == expected[pixel].Color);
			CHECK(actual[pixel].Opacity == expected[pixel].Opacity);
		}
	};

	Seed = 0x5EEDu;
	for (std::uint32_t index = 0; index < 1500; index++) {
		std::size_t const pixel = Next_Random() % 37;
		int const depth = static_cast<int>(Next_Random() % 9) - 4;
		unsigned char const opacity = static_cast<unsigned char>(Next_Random() % 101);
		submit(pixel, depth, index + 1, opacity);
	}
	submit(3, INT_MIN, 1501, 100);
	submit(3, INT_MAX, 1502, 100);
	verify();
	verify();
	submit(3, INT_MAX, 1503, 50);
	submit(36, -4, 1504, 25);
	submit(3, INT_MIN, 1505, 25);
	submit(3, 0, 1506, 50);
	verify();

	compositor.Reset(37);
	submitted.clear();
	submit(3, 0, 1599, 100);
	verify();

	compositor.Reset(5);
	submitted.clear();
	actual.resize(5);
	for (std::uint32_t index = 0; index < 64; index++) {
		submit(0, static_cast<int>(index), index + 2000, 25);
		submit(1, 64 - static_cast<int>(index), index + 2100, 50);
		submit(2, 0, index + 2200, 75);
	}
	submit(4, 0, 1600, 100);
	submit(4, 0, 1601, 50);
	submit(0, -1, 1602, 25);
	verify();
	compositor.Reset(0);
	actual.clear();
	submitted.clear();
	verify();
}


TEST_CASE("fragment compositor orders an inline fragment among overflow depth ties")
{
	FragmentCompositing::Compositor compositor(2);
	FragmentCompositing::CompositedPixel output[2];
	BlendTestContext context;
	REQUIRE(compositor.Add_Fragment(0, 10, 1, 50));
	REQUIRE(compositor.Add_Fragment(0, 10, 2, 50));
	REQUIRE(compositor.Add_Fragment(0, 20, 3, 50));
	REQUIRE(compositor.Add_Fragment(1, 0, 8, 100));
	REQUIRE(compositor.Resolve(output, Blend_Test_Fragment, &context));
	CHECK(context.DrawOrder == std::vector<std::uint32_t>{ 1, 2, 3, 8 });

	REQUIRE(compositor.Add_Fragment(0, 5, 4, 50));
	REQUIRE(compositor.Add_Fragment(0, 5, 5, 50));
	REQUIRE(compositor.Add_Fragment(0, 0, 6, 50));
	REQUIRE(compositor.Add_Fragment(0, 10, 7, 50));
	context.DrawOrder.clear();
	REQUIRE(compositor.Resolve(output, Blend_Test_Fragment, &context));
	CHECK(context.DrawOrder == std::vector<std::uint32_t>{ 6, 4, 5, 1, 2, 7, 3, 8 });

	compositor.Reset(2);
	REQUIRE(compositor.Add_Fragment(0, 10, 9, 50));
	REQUIRE(compositor.Add_Fragment(0, 10, 10, 50));
	REQUIRE(compositor.Add_Fragment(0, 0, 11, 50));
	context.DrawOrder.clear();
	REQUIRE(compositor.Resolve(output, Blend_Test_Fragment, &context));
	CHECK(context.DrawOrder == std::vector<std::uint32_t>{ 11, 9, 10 });
}


TEST_CASE("fragment compositor rejects invalid fragment and output bounds")
{
	FragmentCompositing::Compositor compositor(1);
	FragmentCompositing::CompositedPixel output[1];

	CHECK_FALSE(compositor.Add_Fragment(1, 0, 100, 100));
	CHECK_FALSE(compositor.Add_Fragment(0, 0, 100, 101));
	CHECK_FALSE(compositor.Resolve(std::span<FragmentCompositing::CompositedPixel>(), Blend_Test_Fragment, nullptr));
	CHECK_FALSE(compositor.Resolve(output, nullptr, nullptr));
	CHECK_FALSE(compositor.Resolve_Active(0, Blend_Test_Fragment, nullptr,
		[](std::size_t, FragmentCompositing::CompositedPixel const &, void *) {}, nullptr));
	CHECK_FALSE(compositor.Resolve_Active(1, nullptr, nullptr,
		[](std::size_t, FragmentCompositing::CompositedPixel const &, void *) {}, nullptr));
	CHECK_FALSE(compositor.Resolve_Active(1, Blend_Test_Fragment, nullptr, nullptr, nullptr));
}


TEST_CASE("fragment compositor reports only occupied pixels in order")
{
	struct Output {
		std::vector<FragmentCompositing::CompositedPixel> Pixels;
		std::vector<std::size_t> Indices;
	};
	Output output{ std::vector<FragmentCompositing::CompositedPixel>(65, { 99, 99 }), {} };
	BlendTestContext context;
	FragmentCompositing::Compositor compositor(65);
	auto sink = [](std::size_t pixel, FragmentCompositing::CompositedPixel const & value, void * sink_context) {
		Output & destination = *static_cast<Output *>(sink_context);
		destination.Indices.push_back(pixel);
		destination.Pixels[pixel] = value;
	};
	REQUIRE(compositor.Add_Fragment(64, 0, 40, 100));
	REQUIRE(compositor.Add_Fragment(0, 0, 20, 100));
	REQUIRE(compositor.Resolve_Active(65, Blend_Test_Fragment, &context, sink, &output));
	CHECK(output.Indices == std::vector<std::size_t>{ 0, 64 });
	CHECK(output.Pixels[1].Color == 99);
	CHECK(output.Pixels[64].Color == 40);

	REQUIRE(compositor.Add_Fragment(63, 0, 30, 100));
	output.Indices.clear();
	context.DrawOrder.clear();
	REQUIRE(compositor.Resolve_Active(65, Blend_Test_Fragment, &context, sink, &output));
	CHECK(output.Indices == std::vector<std::size_t>{ 0, 63, 64 });
	CHECK(context.DrawOrder == std::vector<std::uint32_t>{ 20, 30, 40 });

	compositor.Reset(65);
	output.Indices.clear();
	REQUIRE(compositor.Resolve_Active(65, Blend_Test_Fragment, &context, sink, &output));
	CHECK(output.Indices.empty());
}


TEST_CASE("fragment compositor visits sparse pixels in order across word boundaries")
{
	FragmentCompositing::Compositor compositor(130);
	std::vector<FragmentCompositing::CompositedPixel> output(130, { 99, 99 });
	BlendTestContext context;
	for (std::size_t pixel : { 129u, 128u, 127u, 64u, 63u, 1u, 0u }) {
		REQUIRE(compositor.Add_Fragment(pixel, 10, static_cast<std::uint32_t>(pixel + 1), 100));
	}
	REQUIRE(compositor.Add_Fragment(62, 10, 200, 0));
	REQUIRE(compositor.Add_Fragment(64, 10, 250, 50));
	REQUIRE(compositor.Resolve(output, Blend_Test_Fragment, &context));
	CHECK(context.DrawOrder == std::vector<std::uint32_t>{ 1, 2, 64, 65, 250, 128, 129, 130 });
	CHECK(output[62].Color == 0);
	CHECK(output[62].Opacity == 0);
	CHECK(output[129].Color == 130);

	REQUIRE(compositor.Add_Fragment(65, -1, 201, 100));
	context.DrawOrder.clear();
	REQUIRE(compositor.Resolve(output, Blend_Test_Fragment, &context));
	CHECK(context.DrawOrder == std::vector<std::uint32_t>{ 1, 2, 64, 65, 250, 201, 128, 129, 130 });

	compositor.Reset(65);
	output.resize(65);
	context.DrawOrder.clear();
	REQUIRE(compositor.Add_Fragment(64, 0, 77, 100));
	REQUIRE(compositor.Resolve(output, Blend_Test_Fragment, &context));
	CHECK(context.DrawOrder == std::vector<std::uint32_t>{ 77 });
	CHECK(output[63].Color == 0);
	CHECK(output[64].Color == 77);

	compositor.Reset(0);
	output.clear();
	context.DrawOrder.clear();
	REQUIRE(compositor.Resolve(output, Blend_Test_Fragment, &context));
	CHECK(context.DrawOrder.empty());

	compositor.Reset(65536);
	output.resize(65536);
	REQUIRE(compositor.Add_Fragment(65535, 0, 88, 100));
	REQUIRE(compositor.Resolve(output, Blend_Test_Fragment, &context));
	CHECK(context.DrawOrder == std::vector<std::uint32_t>{ 88 });
	CHECK(output[65535].Color == 88);

	compositor.Reset(65536);
	context.DrawOrder.clear();
	REQUIRE(compositor.Add_Fragment(65535, 0, 88, 0));
	REQUIRE(compositor.Resolve(output, Blend_Test_Fragment, &context));
	CHECK(context.DrawOrder.empty());
	CHECK(output[65535].Color == 0);
}
