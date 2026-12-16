/*
 * Reads the picture size or the audio format at the head of an elementary
 * stream, so that a demultiplexer can announce them with its output pids.
 *
 * The filter graph is resolved from the properties of the pids, before any
 * data flows. A video pid without a size is refused by the decoders that
 * allocate their pictures up front, and an audio pid without a rate reaches
 * the encoder unconfigured. GPAC's demultiplexer leaves both to the reframers,
 * which only read them later.
 *
 * Copyright (c) Bevara 2026, GNU Lesser General Public License 2.1 or later
 */
#include "es_probe.h"
#include <string.h>

/* ------------------------------------------------------------ bit reader */

typedef struct
{
	const u8 *data;
	u32 size, pos; /*pos in bits*/
	Bool error;
} Bits;

static u32 get_bits(Bits *b, u32 n)
{
	u32 v = 0;
	while (n--) {
		if ((b->pos >> 3) >= b->size) {
			b->error = GF_TRUE;
			return 0;
		}
		v = (v << 1) | ((b->data[b->pos >> 3] >> (7 - (b->pos & 7))) & 1);
		b->pos++;
	}
	return v;
}

static void skip_bits(Bits *b, u32 n)
{
	b->pos += n;
	if ((b->pos >> 3) > b->size) b->error = GF_TRUE;
}

static u32 get_ue(Bits *b)
{
	u32 zeros = 0;
	while (!get_bits(b, 1)) {
		if (b->error || (++zeros > 31)) {
			b->error = GF_TRUE;
			return 0;
		}
	}
	return zeros ? ((1u << zeros) - 1 + get_bits(b, zeros)) : 0;
}

static s32 get_se(Bits *b)
{
	u32 v = get_ue(b);
	return (v & 1) ? (s32) ((v + 1) / 2) : -(s32) (v / 2);
}

/* ------------------------------------------------------------ video */

/*offset of the byte that follows the next 00 00 01 from pos, or size*/
static u32 next_start_code(const u8 *d, u32 size, u32 pos)
{
	for (; pos + 3 < size; pos++) {
		if (!d[pos] && !d[pos+1] && (d[pos+2] == 1)) return pos + 3;
	}
	return size;
}

/*copies a NAL unit without its emulation prevention bytes*/
static u32 unescape(const u8 *d, u32 size, u8 *out, u32 out_max)
{
	u32 i, n = 0, zeros = 0;
	for (i = 0; (i < size) && (n < out_max); i++) {
		if ((zeros >= 2) && (d[i] == 3)) {
			zeros = 0;
			continue;
		}
		zeros = d[i] ? 0 : zeros + 1;
		out[n++] = d[i];
	}
	return n;
}

static void skip_scaling_list(Bits *b, u32 count)
{
	s32 last = 8, next = 8;
	u32 i;
	for (i = 0; (i < count) && !b->error; i++) {
		if (next) next = (last + get_se(b) + 256) % 256;
		if (next) last = next;
	}
}

static Bool avc_sps(Bits *b, ESProbeInfo *info)
{
	u32 profile, chroma = 1, separate = 0, i, n, frame_mbs_only, w, h;
	u32 crop[4] = {0}, unit_x, unit_y;

	skip_bits(b, 8);
	profile = get_bits(b, 8);
	skip_bits(b, 16);
	get_ue(b);
	switch (profile) {
	case 100: case 110: case 122: case 244: case 44: case 83: case 86:
	case 118: case 128: case 138: case 139: case 134: case 135:
		chroma = get_ue(b);
		if (chroma == 3) separate = get_bits(b, 1);
		get_ue(b);
		get_ue(b);
		skip_bits(b, 1);
		if (get_bits(b, 1)) {
			n = (chroma == 3) ? 12 : 8;
			for (i = 0; i < n; i++) {
				if (get_bits(b, 1)) skip_scaling_list(b, (i < 6) ? 16 : 64);
			}
		}
		break;
	}
	get_ue(b);
	n = get_ue(b);
	if (!n) {
		get_ue(b);
	} else if (n == 1) {
		skip_bits(b, 1);
		get_se(b);
		get_se(b);
		n = get_ue(b);
		if (n > 255) return GF_FALSE;
		for (i = 0; i < n; i++) get_se(b);
	}
	get_ue(b);
	skip_bits(b, 1);
	w = (get_ue(b) + 1) * 16;
	h = (get_ue(b) + 1) * 16;
	frame_mbs_only = get_bits(b, 1);
	if (!frame_mbs_only) {
		h *= 2;
		skip_bits(b, 1);
	}
	skip_bits(b, 1);
	if (get_bits(b, 1)) {
		for (i = 0; i < 4; i++) crop[i] = get_ue(b);
	}
	if (b->error || (chroma > 3)) return GF_FALSE;

	if (separate) chroma = 0;
	unit_x = ((chroma == 1) || (chroma == 2)) ? 2 : 1;
	unit_y = ((chroma == 1) ? 2 : 1) * (2 - frame_mbs_only);
	if ((unit_x * (crop[0] + crop[1]) >= w) || (unit_y * (crop[2] + crop[3]) >= h)) return GF_FALSE;
	info->width = w - unit_x * (crop[0] + crop[1]);
	info->height = h - unit_y * (crop[2] + crop[3]);
	return GF_TRUE;
}

static Bool hevc_sps(Bits *b, ESProbeInfo *info)
{
	u32 layers, chroma, separate = 0, i, w, h, crop[4] = {0}, unit_x, unit_y;
	Bool has_profile[8] = {0}, has_level[8] = {0};

	skip_bits(b, 16);
	skip_bits(b, 4);
	layers = get_bits(b, 3);
	skip_bits(b, 1);
	/*profile_tier_level*/
	skip_bits(b, 96);
	for (i = 0; i < layers; i++) {
		has_profile[i] = get_bits(b, 1);
		has_level[i] = get_bits(b, 1);
	}
	if (layers) skip_bits(b, 2 * (8 - layers));
	for (i = 0; i < layers; i++) {
		if (has_profile[i]) skip_bits(b, 88);
		if (has_level[i]) skip_bits(b, 8);
	}
	get_ue(b);
	chroma = get_ue(b);
	if (chroma == 3) separate = get_bits(b, 1);
	w = get_ue(b);
	h = get_ue(b);
	if (get_bits(b, 1)) {
		for (i = 0; i < 4; i++) crop[i] = get_ue(b);
	}
	if (b->error || (chroma > 3)) return GF_FALSE;

	if (separate) chroma = 0;
	unit_x = ((chroma == 1) || (chroma == 2)) ? 2 : 1;
	unit_y = (chroma == 1) ? 2 : 1;
	if ((unit_x * (crop[0] + crop[1]) >= w) || (unit_y * (crop[2] + crop[3]) >= h)) return GF_FALSE;
	info->width = w - unit_x * (crop[0] + crop[1]);
	info->height = h - unit_y * (crop[2] + crop[3]);
	return GF_TRUE;
}

static Bool probe_video(ESProbeType type, const u8 *d, u32 size, ESProbeInfo *info)
{
	u32 pos = next_start_code(d, size, 0);

	while (pos < size) {
		u32 next = next_start_code(d, size, pos);
		if (type == ES_PROBE_MPEG12V) {
			if ((d[pos] == 0xB3) && (pos + 4 <= size)) {
				info->width = (d[pos+1] << 4) | (d[pos+2] >> 4);
				info->height = ((d[pos+2] & 0xF) << 8) | d[pos+3];
				/*MPEG-2 sends the high bits in an extension; no transport
				 *stream carries such sizes in MPEG-2*/
				return (info->width && info->height) ? GF_TRUE : GF_FALSE;
			}
		} else {
			Bool is_avc = (type == ES_PROBE_AVC);
			u32 nal = is_avc ? (d[pos] & 0x1F) : ((d[pos] >> 1) & 0x3F);
			/*next == size: the NAL unit may still be incomplete*/
			if ((nal == (is_avc ? 7 : 33)) && (next < size)) {
				u8 rbsp[1024];
				Bits b;
				memset(&b, 0, sizeof(b));
				b.data = rbsp;
				b.size = unescape(d + pos, next - 3 - pos, rbsp, sizeof(rbsp));
				if (is_avc ? avc_sps(&b, info) : hevc_sps(&b, info)) return GF_TRUE;
			}
		}
		pos = next;
	}
	return GF_FALSE;
}

/* ------------------------------------------------------------ audio */

static const u32 aac_rates[16] = {
	96000, 88200, 64000, 48000, 44100, 32000, 24000, 22050,
	16000, 12000, 11025, 8000, 7350, 0, 0, 0
};
static const u8 aac_channels[8] = {0, 1, 2, 3, 4, 5, 6, 8};

static Bool probe_mpega(const u8 *d, u32 size, ESProbeInfo *info)
{
	static const u32 rates[3] = {44100, 48000, 32000};
	u32 i;
	for (i = 0; i + 4 <= size; i++) {
		u32 version, sr;
		if ((d[i] != 0xFF) || ((d[i+1] & 0xE0) != 0xE0)) continue;
		version = (d[i+1] >> 3) & 3;
		sr = (d[i+2] >> 2) & 3;
		/*reserved version, layer, bitrate or rate*/
		if ((version == 1) || !((d[i+1] >> 1) & 3) || ((d[i+2] >> 4) == 15) || (sr == 3)) continue;
		info->sample_rate = rates[sr] >> ((version == 3) ? 0 : (version == 2) ? 1 : 2);
		info->channels = ((d[i+3] >> 6) == 3) ? 1 : 2;
		return GF_TRUE;
	}
	return GF_FALSE;
}

static Bool probe_adts(const u8 *d, u32 size, ESProbeInfo *info)
{
	u32 i;
	for (i = 0; i + 7 <= size; i++) {
		u32 rate, ch, len;
		if ((d[i] != 0xFF) || ((d[i+1] & 0xF6) != 0xF0)) continue;
		rate = aac_rates[(d[i+2] >> 2) & 0xF];
		ch = aac_channels[((d[i+2] & 1) << 2) | (d[i+3] >> 6)];
		len = ((d[i+3] & 3) << 11) | (d[i+4] << 3) | (d[i+5] >> 5);
		if (!rate || (len < 7)) continue;
		/*check the next frame when it is there*/
		if ((i + len + 1 < size) && ((d[i+len] != 0xFF) || ((d[i+len+1] & 0xF6) != 0xF0))) continue;
		info->sample_rate = rate;
		/*0: the layout is in the stream, stereo is the usual case*/
		info->channels = ch ? ch : 2;
		return GF_TRUE;
	}
	return GF_FALSE;
}

static Bool probe_latm(const u8 *d, u32 size, ESProbeInfo *info)
{
	u32 i;
	for (i = 0; i + 10 <= size; i++) {
		u32 idx, rate, ch;
		Bits b;
		if ((d[i] != 0x56) || ((d[i+1] & 0xE0) != 0xE0)) continue;
		memset(&b, 0, sizeof(b));
		b.data = d + i + 3;
		b.size = size - i - 3;
		/*useSameStreamMux, then audioMuxVersion: only version 0 is read*/
		if (get_bits(&b, 1) || get_bits(&b, 1)) continue;
		/*allStreamsSameTimeFraming, numSubFrames, numProgram, numLayer*/
		skip_bits(&b, 1 + 6 + 4 + 3);
		if (get_bits(&b, 5) == 31) skip_bits(&b, 6);
		idx = get_bits(&b, 4);
		rate = (idx == 15) ? get_bits(&b, 24) : aac_rates[idx];
		ch = get_bits(&b, 4);
		if (b.error || !rate || (ch > 7)) continue;
		info->sample_rate = rate;
		info->channels = ch ? aac_channels[ch] : 2;
		return GF_TRUE;
	}
	return GF_FALSE;
}

static Bool probe_ac3(const u8 *d, u32 size, ESProbeInfo *info)
{
	static const u32 rates[3] = {48000, 44100, 32000};
	static const u8 channels[8] = {2, 1, 2, 3, 3, 4, 4, 5};
	u32 i;
	for (i = 0; i + 8 <= size; i++) {
		u32 bsid, code, acmod, lfe;
		Bits b;
		if ((d[i] != 0x0B) || (d[i+1] != 0x77)) continue;
		bsid = d[i+5] >> 3;
		if (bsid > 16) continue;
		memset(&b, 0, sizeof(b));
		b.data = d + i;
		b.size = 8;
		code = d[i+4] >> 6;
		if (bsid <= 10) {
			if ((code == 3) || ((d[i+4] & 0x3F) > 37)) continue;
			info->sample_rate = rates[code];
			if (bsid > 8) info->sample_rate >>= bsid - 8;
			b.pos = 6 * 8;
			acmod = get_bits(&b, 3);
			if ((acmod & 1) && (acmod != 1)) skip_bits(&b, 2);
			if (acmod & 4) skip_bits(&b, 2);
			if (acmod == 2) skip_bits(&b, 2);
			lfe = get_bits(&b, 1);
		} else {
			u32 code2 = (d[i+4] >> 4) & 3;
			if (code == 3) {
				if (code2 == 3) continue;
				info->sample_rate = rates[code2] / 2;
			} else {
				info->sample_rate = rates[code];
			}
			acmod = (d[i+4] >> 1) & 7;
			lfe = d[i+4] & 1;
		}
		info->channels = channels[acmod] + lfe;
		return GF_TRUE;
	}
	return GF_FALSE;
}

Bool es_probe(ESProbeType type, const u8 *data, u32 size, ESProbeInfo *info)
{
	switch (type) {
	case ES_PROBE_MPEG12V:
	case ES_PROBE_AVC:
	case ES_PROBE_HEVC:
		return probe_video(type, data, size, info);
	case ES_PROBE_MPEGA:
		return probe_mpega(data, size, info);
	case ES_PROBE_ADTS:
		return probe_adts(data, size, info);
	case ES_PROBE_LATM:
		return probe_latm(data, size, info);
	case ES_PROBE_AC3:
		return probe_ac3(data, size, info);
	default:
		return GF_TRUE;
	}
}
