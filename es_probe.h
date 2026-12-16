/*
 * Reads the picture size or the audio format at the head of an elementary
 * stream, so that a demultiplexer can announce them with its output pids.
 *
 * Copyright (c) Bevara 2026, GNU Lesser General Public License 2.1 or later
 */
#ifndef ES_PROBE_H
#define ES_PROBE_H

#include <gpac/setup.h>

typedef enum
{
	ES_PROBE_NONE = 0,
	ES_PROBE_MPEG12V,
	ES_PROBE_AVC,
	ES_PROBE_HEVC,
	ES_PROBE_MPEGA,
	ES_PROBE_ADTS,
	ES_PROBE_LATM,
	ES_PROBE_AC3 /*and E-AC-3, same syncword*/
} ESProbeType;

typedef struct
{
	u32 width, height;
	u32 sample_rate, channels;
} ESProbeInfo;

/*returns GF_TRUE once the header has been found in data, and fills info*/
Bool es_probe(ESProbeType type, const u8 *data, u32 size, ESProbeInfo *info);

#endif
