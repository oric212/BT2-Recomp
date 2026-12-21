// Shared by the full-screen layer shaders (screen_layers.comp, filtered_layers.comp), which define SAMPLES and the
// buffer words[] first: a PSMCT32 pixel's word in GS memory, a layer's state on one sample as paraLLEl-GS's ubershader
// shades it, and a pixel's samples stored as the renderer stores its tiles.
const uint FLAG_TME = 1u, FLAG_TCC = 2u, FLAG_MODULATE = 4u, FLAG_PALETTE = 8u, FLAG_TEXEL_SAMPLES = 16u;
const uint FLAG_ABE = 32u, FLAG_ATE = 64u, FLAG_DATE = 128u, FLAG_DATM = 256u, FLAG_PABE = 512u, FLAG_COLCLAMP = 1024u, FLAG_FBA = 2048u;

uint ct32_word(uint block, uint width, uvec2 p)
{
	uint bx = (p.x & 63u) >> 3u, by = (p.y & 31u) >> 3u;
	uint b = (bx & 1u) | ((by & 1u) << 1u) | ((bx & 2u) << 1u) | ((by & 2u) << 2u) | ((bx & 4u) << 2u);
	uint px = p.x & 7u, py = p.y & 7u;
	uint pixel = (px & 1u) | ((py & 1u) << 1u) | ((px & 6u) << 1u) | ((py & 6u) << 3u);
	return (block * 64u + ((p.y >> 5u) * width + (p.x >> 6u)) * 2048u + b * 64u + pixel) & 0xFFFFFu;
}

uint channel(uint word, uint c) { return (word >> (8u * c)) & 0xFFu; }

bool alpha_test(uint atst, uint aref, int alpha)
{
	int r = int(aref);
	switch (atst)
	{
	case 0u: return false;
	case 2u: return alpha < r;
	case 3u: return alpha <= r;
	case 4u: return alpha == r;
	case 5u: return alpha >= r;
	case 6u: return alpha > r;
	case 7u: return alpha != r;
	default: return true;
	}
}

// One sample through one layer (state: x: flags; y: the vertex colour; z: the frame mask; w: blend A, B, C, D (2 bits
// each), FIX (8), AREF (8), ATST (3), AFAIL (2)): the colour written, or the old one when nothing is.
uint shade(uvec4 state, uint texel, uint fb, inout bool written)
{
	uint flags = state.x;
	ivec4 vertex = ivec4(channel(state.y, 0u), channel(state.y, 1u), channel(state.y, 2u), channel(state.y, 3u));
	ivec4 colour = vertex;
	if ((flags & FLAG_TME) != 0u)
	{
		ivec4 t = ivec4(channel(texel, 0u), channel(texel, 1u), channel(texel, 2u), channel(texel, 3u));
		if ((flags & FLAG_MODULATE) != 0u)
		{
			colour = min((vertex * t) >> 7, ivec4(255));
			if ((flags & FLAG_TCC) == 0u)
				colour.a = vertex.a;
		}
		else
		{
			colour = t;
			if ((flags & FLAG_TCC) == 0u)
				colour.a = vertex.a;
		}
	}

	ivec4 old = ivec4(channel(fb, 0u), channel(fb, 1u), channel(fb, 2u), channel(fb, 3u));
	bool write_fb = true, write_alpha = true;
	uint blend = state.w;
	if ((flags & FLAG_ATE) != 0u && !alpha_test(bitfieldExtract(blend, 24, 3), bitfieldExtract(blend, 16, 8), colour.a))
	{
		uint afail = bitfieldExtract(blend, 27, 2);
		if (afail == 0u)
			return fb;              // KEEP
		if (afail == 2u)
			write_fb = write_alpha = false; // ZB_ONLY
		else if (afail == 3u)
			write_alpha = false;    // RGB_ONLY
	}
	if ((flags & FLAG_DATE) != 0u && (old.a >= 128) != ((flags & FLAG_DATM) != 0u))
		return fb;

	ivec3 rgb = colour.rgb;
	if ((flags & FLAG_ABE) != 0u && !((flags & FLAG_PABE) != 0u && colour.a < 128))
	{
		uint a = bitfieldExtract(blend, 0, 2), b = bitfieldExtract(blend, 2, 2), c = bitfieldExtract(blend, 4, 2), d = bitfieldExtract(blend, 6, 2);
		ivec3 A = a == 0u ? colour.rgb : (a == 1u ? old.rgb : ivec3(0));
		ivec3 B = b == 0u ? colour.rgb : (b == 1u ? old.rgb : ivec3(0));
		int C = c == 0u ? colour.a : (c == 1u ? old.a : int(bitfieldExtract(blend, 8, 8)));
		ivec3 D = d == 0u ? colour.rgb : (d == 1u ? old.rgb : ivec3(0));
		rgb = (((A - B) * C) >> 7) + D;
	}
	int alpha = write_alpha ? colour.a : old.a;
	if (!write_fb)
		rgb = old.rgb;
	ivec4 result = ivec4(rgb, alpha);
	result = (flags & FLAG_COLCLAMP) != 0u ? clamp(result, ivec4(0), ivec4(255)) : (result & ivec4(255));
	uint packed = uint(result.r) | (uint(result.g) << 8u) | (uint(result.b) << 16u) | (uint(result.a) << 24u);
	if ((flags & FLAG_FBA) != 0u && write_alpha)
		packed |= 0x80000000u;

	uint mask = state.z;
	if (mask == ~0u || !(write_fb || write_alpha))
		return fb;
	written = true;
	return (packed & ~mask) | (fb & mask);
}

// Stores a written pixel: its samples kept only where they differ, resolved in the renderer's order of sums.
void store_samples(uint ci, uint plane, bool reference, uint colour[SAMPLES])
{
	bool differ = false;
	for (uint s = 1u; s < SAMPLES; s++)
		differ = differ || colour[s] != colour[0];
	if (!differ || !reference)
	{
		words[ci] = colour[0];
		if (reference)
			words[ci + plane] = 0u;
		return;
	}
	// Without fused multiply-adds, as the renderer sums across lanes: a tie then rounds as it does there.
	precise vec4 sum[SAMPLES];
	for (uint s = 0u; s < SAMPLES; s++)
	{
		words[ci + (s + 2u) * plane] = colour[s];
		sum[s] = unpackUnorm4x8(colour[s]);
	}
	for (uint stride = SAMPLES >> 1u; stride >= 1u; stride >>= 1u)
	{
		precise vec4 next[SAMPLES];
		for (uint s = 0u; s < SAMPLES; s++)
			next[s] = sum[s] + sum[s ^ stride];
		for (uint s = 0u; s < SAMPLES; s++)
			sum[s] = next[s];
	}
	words[ci] = packUnorm4x8(sum[0] / float(SAMPLES));
	words[ci + plane] = ~0u;
}
