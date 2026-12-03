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

#include <cstring>
#include <climits>
#include <vector>

#include "voxdrsys.h"
#include "voxlib.h"
#include "fragmentcompositor.hh"
#include "voxeltranslucency.hh"

#include "voxelgolden.h"

#include "doctest/doctest.h"

void __cdecl Draw_Voxel_Regular_Normals(VoxelFuncArgumentStruct * state);
void __cdecl Draw_Voxel_Regular_Normals_ZBuffer(VoxelFuncArgumentStruct * state);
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
	VoxelTranslucency::PaletteBlendContext context = { palette, color_lookup.data() };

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
	VoxelTranslucency::PaletteBlendContext context = { house_palette, color_lookup.data() };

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


TEST_CASE("fragment compositor rejects invalid fragment and output bounds")
{
	FragmentCompositing::Compositor compositor(1);
	FragmentCompositing::CompositedPixel output[1];

	CHECK_FALSE(compositor.Add_Fragment(1, 0, 100, 100));
	CHECK_FALSE(compositor.Add_Fragment(0, 0, 100, 101));
	CHECK_FALSE(compositor.Resolve(std::span<FragmentCompositing::CompositedPixel>(), Blend_Test_Fragment, nullptr));
	CHECK_FALSE(compositor.Resolve(output, nullptr, nullptr));
}
