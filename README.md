# mpegdmx

This filter demultiplexes MPEG transport streams (.ts, and .m2ts/.mts as written by Blu-ray discs and AVCHD camcorders) and MPEG program streams (.vob, .mpg). A .mpg that is a bare MPEG-1 or MPEG-2 video stream is handed over whole to the decoder. It reads the picture size and the audio format at the head of each stream, so that decoders and encoders are set up before the first packet. LPCM sound is skipped, scrambled streams are not read, and only one video is kept when a transport stream carries several programs.

## Decoders to go with it

This module only separates the streams. Add `isobmff_1` and `libx264_1` to
write the mp4 that the browser plays, and the decoders of what the file holds:

| File | `with` |
|---|---|
| H.264 + AAC (HLS) | `mpegdmx_1;isobmff_1;libx264_1;libfaad_1` |
| H.264 + AC-3 (AVCHD, broadcast) | `mpegdmx_1;isobmff_1;libx264_1;liba52_1;libopusenc_1` |
| MPEG-2 + MP2 (broadcast, Video CD) | `mpegdmx_1;isobmff_1;libx264_1;libmpeg2_1;libmad_1;libopusenc_1` |
| MPEG-2 + AC-3 (DVD) | `mpegdmx_1;isobmff_1;libx264_1;libmpeg2_1;liba52_1;libopusenc_1` |
| HEVC + AAC | `mpegdmx_1;isobmff_1;libx264_1;libde265_1;libfaad_1` |

H.264 needs no decoder: it goes into the mp4 as it is.

## Sources

The two demultiplexers, `m2tsdmx` and `m2psdmx`, are GPAC's (`dmx_m2ts.c`,
`mpegts.c`, `dmx_mpegps.c`, `mpeg2_ps.c`, `media_extract.c`). What was changed
is marked `Bevara:` in the code; `es_probe.c`, which reads the stream headers,
is new.

## Requirements

[CMake](https://cmake.org/) is used as a build system. To install it, follow
[Debian build instructions](developing_in_debian.md).

[Emscripten SDK](https://emscripten.org/) is required for building
WebAssembly artifacts. To install it, follow the
[Download and Install](https://emscripten.org/docs/getting_started/downloads.html)
guide:

```bash
cd $OPT

# Get the emsdk repo.
git clone https://github.com/emscripten-core/emsdk.git

# Enter that directory.
cd emsdk

# Download and install the latest SDK tools.
./emsdk install latest

# Make the "latest" SDK "active" for the current user. (writes ~/.emscripten file)
./emsdk activate latest
```

## Building the accessor

```bash
# Setup EMSDK and other environment variables. In practice EMSDK is set to be
# $OPT/emsdk.
source $OPT/emsdk/emsdk_env.sh

# Assuming you are in the root level of the cloned repo :
emcmake cmake .
emmake make
```

Once built, you can use and distribute mpegdmx_1.wasm with your universal tags.

## Documentation

For more details, please visit our documentation at https://bevara.com/documentation/develop/.
