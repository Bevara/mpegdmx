/*
 *			GPAC - Multimedia Framework C SDK
 *
 *			Copyright (c) Telecom ParisTech 2000-2026
 *
 *  This file is part of GPAC. Distributed under the GNU Lesser General Public
 *  License, version 2.1 or later.
 *
 *  Four functions of GPAC's media_tools (media_import.c and av_parsers.c),
 *  unchanged, that the demultiplexers call and the solver does not export.
 */

#include <gpac/avparse.h>
#include <gpac/bitstream.h>
#include <gpac/media_tools.h>
#include <gpac/internal/media_dev.h>

#ifndef MPEG12_START_CODE_PREFIX
#define MPEG12_START_CODE_PREFIX		0x000001
#endif

void gf_media_get_video_timing(Double fps, u32 *timescale, u32 *dts_inc)
{
	u32 fps_1000 = (u32) (fps*1000 + 0.5);
	/*handle all drop-frame formats*/
	if (fps_1000==29970) {
		*timescale = 30000;
		*dts_inc = 1001;
	}
	else if (fps_1000==23976) {
		*timescale = 24000;
		*dts_inc = 1001;
	}
	else if (fps_1000==59940) {
		*timescale = 60000;
		*dts_inc = 1001;
	} else {
		*timescale = fps_1000;
		*dts_inc = 1000;
	}
}

u32 const bitrate_table[5][15] = {
	/* MPEG-1 */
	{	0,  32000,  64000,  96000, 128000, 160000, 192000, 224000,  /* Layer I   */
		256000, 288000, 320000, 352000, 384000, 416000, 448000
	},
	{	0,  32000,  48000,  56000,  64000,  80000,  96000, 112000,  /* Layer II  */
		128000, 160000, 192000, 224000, 256000, 320000, 384000
	},
	{	0,  32000,  40000,  48000,  56000,  64000,  80000,  96000,  /* Layer III */
		112000, 128000, 160000, 192000, 224000, 256000, 320000
	},

	/* MPEG-2 LSF */
	{	0,  32000,  48000,  56000,  64000,  80000,  96000, 112000,  /* Layer I   */
		128000, 144000, 160000, 176000, 192000, 224000, 256000
	},
	{	0,   8000,  16000,  24000,  32000,  40000,  48000,  56000,  /* Layers    */
		64000,  80000,  96000, 112000, 128000, 144000, 160000
	} /* II & III  */
};

u32 gf_mp3_bit_rate(u32 hdr)
{
	u8 version = gf_mp3_version(hdr);
	u8 layer = gf_mp3_layer(hdr);
	u8 bitRateIndex = (hdr >> 12) & 0xF;
	u32 lidx;
	/*MPEG-1*/
	if (version & 1) {
		if (!layer) {
			GF_LOG(GF_LOG_ERROR, GF_LOG_CODING, ("[MPEG-1/2 Audio] layer index not valid\n"));
			return 0;
		}
		lidx = layer - 1;
	}
	/*MPEG-2/2.5*/
	else {
		lidx = 3 + (layer >> 1);
	}
	if (lidx>4) {
		GF_LOG(GF_LOG_ERROR, GF_LOG_CODING, ("[MPEG-1/2 Audio] layer index not valid\n"));
		return 0;
	}
	if (bitRateIndex>14) {
		GF_LOG(GF_LOG_ERROR, GF_LOG_CODING, ("[MPEG-1/2 Audio] Bitrate index not valid\n"));
		return 0;
	}
	return bitrate_table[lidx][bitRateIndex];
}

s32 gf_mv12_next_start_code(unsigned char *pbuffer, u32 buflen, u32 *optr, u32 *scode)
{
	u32 value;
	u32 offset;

	if (buflen < 4) return -1;
	for (offset = 0; offset < buflen - 3; offset++, pbuffer++) {
#ifdef GPAC_BIG_ENDIAN
		value = *(u32 *)pbuffer >> 8;
#else
		value = (pbuffer[0] << 16) | (pbuffer[1] << 8) | (pbuffer[2] << 0);
#endif

		if (value == MPEG12_START_CODE_PREFIX) {
			*optr = offset;
			*scode = (value << 8) | pbuffer[3];
			return 0;
		}
	}
	return -1;
}

GF_Err gf_media_vc1_seq_header_to_dsi(const u8 *seq_hdr, u32 seq_hdr_len, u8 **dsi, u32 *dsi_size)
{
	GF_BitStream *bs;
	u8 level=0, interlace=0;
	u8 profile=12;
	u8 *sqhdr = memchr(seq_hdr+1, 0x0F, seq_hdr_len);
	if (sqhdr) {
		u32 skip = (u32) (sqhdr - seq_hdr);
		seq_hdr+=skip;
		seq_hdr_len-=skip;
		if (seq_hdr_len > 1) {
			bs = gf_bs_new(seq_hdr+1, seq_hdr_len-1, GF_BITSTREAM_READ);
			profile = gf_bs_read_int(bs, 2);
			if (profile==3) {
				level = gf_bs_read_int(bs, 3);
				/*cfmt*/gf_bs_read_int(bs, 2);
				/*fps*/gf_bs_read_int(bs, 3);
				/*btrt*/gf_bs_read_int(bs, 5);
				gf_bs_read_int(bs, 1);
				/*mw*/gf_bs_read_int(bs, 12);
				/*mh*/gf_bs_read_int(bs, 12);
				/*bcast*/gf_bs_read_int(bs, 1);
				interlace = gf_bs_read_int(bs, 1);
			}
			gf_bs_del(bs);
		}
	}
	*dsi_size = seq_hdr_len+7;
	*dsi = gf_malloc(seq_hdr_len+7);
	if (! (*dsi) ) return  GF_OUT_OF_MEM;

	bs = gf_bs_new(*dsi, *dsi_size, GF_BITSTREAM_WRITE);
	gf_bs_write_int(bs, 12, 4); //profile
	gf_bs_write_int(bs, level, 3); //level
	gf_bs_write_int(bs, 0, 1); //reserved
	gf_bs_write_int(bs, level, 3); //level
	gf_bs_write_int(bs, 0, 1); //cbr
	gf_bs_write_int(bs, 0, 6); //reserved
	gf_bs_write_int(bs, !interlace, 1); //no interlace
	gf_bs_write_int(bs, 1, 1); //no multiple seq
	gf_bs_write_int(bs, 1, 1); //no multiple entry
	gf_bs_write_int(bs, 1, 1); //no slice present
	gf_bs_write_int(bs, 0, 1); //no b-frames
	gf_bs_write_int(bs, 0, 1); //reserved
	gf_bs_write_u32(bs, 0xFFFFFFFF); //framerate
	gf_bs_write_data(bs, seq_hdr, seq_hdr_len); //VOS
	gf_bs_del(bs);
	return GF_OK;
}
