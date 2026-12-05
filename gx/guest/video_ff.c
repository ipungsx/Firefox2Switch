/*
 * video_ff.c - libgxvideo_ff.so (LD_PRELOAD) for Firefox ESR (libavcodec.so.59).
 *
 * Bridges Firefox's dynamically loaded FFmpeg 5.1 H.264 decoder to SwitchFox's
 * host NVDEC hardware decoder (gx/video.c) using public libavcodec 59 APIs.
 * Non-H.264 codecs and failed hardware opens pass straight through to FFmpeg.
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <libavcodec/avcodec.h>
#include <libavutil/frame.h>

long gx_video_available(void);
long gx_video_open(const uint8_t *extradata, long size);
long gx_video_send(long handle, const uint8_t *data, long size, int64_t pts);
long gx_video_receive(long handle, void *frame);
long gx_video_copy(long handle, uint8_t *y, long y_stride, uint8_t *u, long u_stride,
		   uint8_t *v, long v_stride);
void gx_video_flush(long handle);
void gx_video_close(long handle);

struct gx_picture {
	int32_t width, height;
	int64_t pts;
	int32_t key;
	int32_t range, primaries, transfer, space;
};

#define MAX_SESSIONS 8

struct ff_session {
	AVCodecContext *ctx;
	long handle;
	int drained;
};

static pthread_mutex_t sess_lock = PTHREAD_MUTEX_INITIALIZER;
static struct ff_session sessions[MAX_SESSIONS];

static void *(*real_dlsym)(void *, const char *);
static int (*real_avcodec_open2)(AVCodecContext *, const AVCodec *, AVDictionary **);
static int (*real_avcodec_send_packet)(AVCodecContext *, const AVPacket *);
static int (*real_avcodec_receive_frame)(AVCodecContext *, AVFrame *);
static void (*real_avcodec_flush_buffers)(AVCodecContext *);
static int (*real_avcodec_close)(AVCodecContext *);
static void (*real_avcodec_free_context)(AVCodecContext **);
static void (*real_av_frame_unref)(AVFrame *);
static int (*real_av_frame_get_buffer)(AVFrame *, int);

static void resolve_real_dlsym(void)
{
	if (real_dlsym)
		return;
#if defined(__aarch64__)
	real_dlsym = dlvsym(RTLD_NEXT, "dlsym", "GLIBC_2.17");
#elif defined(__x86_64__)
	real_dlsym = dlvsym(RTLD_NEXT, "dlsym", "GLIBC_2.2.5");
#endif
	if (!real_dlsym)
		real_dlsym = dlvsym(RTLD_NEXT, "dlsym", "GLIBC_2.34");
}

static int hw_enabled(void)
{
	static int cached = -1;

	if (cached < 0) {
		const char *v = getenv("GX_HW_VIDEO");

		cached = (v && v[0] == '1' && gx_video_available()) ? 1 : 0;
	}
	return cached;
}

static struct ff_session *find_session_locked(AVCodecContext *ctx)
{
	for (int i = 0; i < MAX_SESSIONS; i++)
		if (sessions[i].ctx == ctx)
			return &sessions[i];
	return NULL;
}

static int wrap_avcodec_open2(AVCodecContext *avctx, const AVCodec *codec, AVDictionary **options)
{
	const AVCodec *c = codec ? codec : (avctx ? avctx->codec : NULL);

	if (avctx && c && c->id == AV_CODEC_ID_H264 && hw_enabled() &&
	    real_av_frame_unref && real_av_frame_get_buffer) {
		long handle = gx_video_open(avctx->extradata, avctx->extradata_size);

		if (handle >= 0) {
			pthread_mutex_lock(&sess_lock);
			int slot = -1;

			for (int i = 0; i < MAX_SESSIONS; i++) {
				if (!sessions[i].ctx) {
					slot = i;
					break;
				}
			}
			if (slot >= 0) {
				sessions[slot].ctx = avctx;
				sessions[slot].handle = handle;
				sessions[slot].drained = 0;
				pthread_mutex_unlock(&sess_lock);
				avctx->codec = c;
				avctx->codec_id = AV_CODEC_ID_H264;
				avctx->pix_fmt = AV_PIX_FMT_YUV420P;
				return 0;
			}
			pthread_mutex_unlock(&sess_lock);
			gx_video_close(handle);
		}
	}
	return real_avcodec_open2(avctx, codec, options);
}

static int wrap_avcodec_send_packet(AVCodecContext *avctx, const AVPacket *avpkt)
{
	long handle = -1;

	pthread_mutex_lock(&sess_lock);
	struct ff_session *s = find_session_locked(avctx);

	if (s) {
		handle = s->handle;
		if (!avpkt || avpkt->size <= 0)
			s->drained = 1;
		else
			s->drained = 0;
	}
	pthread_mutex_unlock(&sess_lock);
	if (handle < 0)
		return real_avcodec_send_packet(avctx, avpkt);

	long rc = gx_video_send(handle, avpkt ? avpkt->data : NULL, avpkt ? avpkt->size : 0,
				avpkt ? avpkt->pts : AV_NOPTS_VALUE);
	return rc < 0 ? AVERROR_INVALIDDATA : 0;
}

static int wrap_avcodec_receive_frame(AVCodecContext *avctx, AVFrame *frame)
{
	long handle = -1;
	int drained = 0;

	pthread_mutex_lock(&sess_lock);
	struct ff_session *s = find_session_locked(avctx);

	if (s) {
		handle = s->handle;
		drained = s->drained;
	}
	pthread_mutex_unlock(&sess_lock);
	if (handle < 0)
		return real_avcodec_receive_frame(avctx, frame);

	struct gx_picture p;
	long got = gx_video_receive(handle, &p);

	if (got != 1)
		return drained ? AVERROR_EOF : AVERROR(EAGAIN);

	real_av_frame_unref(frame);
	frame->format = AV_PIX_FMT_YUV420P;
	frame->width = p.width;
	frame->height = p.height;
	avctx->pix_fmt = AV_PIX_FMT_YUV420P;
	avctx->width = avctx->coded_width = p.width;
	avctx->height = avctx->coded_height = p.height;
	int ret = real_av_frame_get_buffer(frame, 32);

	if (ret < 0)
		return ret;
	if (gx_video_copy(handle, frame->data[0], frame->linesize[0],
			  frame->data[1], frame->linesize[1],
			  frame->data[2], frame->linesize[2]) < 0) {
		real_av_frame_unref(frame);
		return AVERROR_INVALIDDATA;
	}
	frame->pts = p.pts;
	frame->pkt_dts = p.pts;
	frame->key_frame = p.key ? 1 : 0;
	frame->color_range = (enum AVColorRange)p.range;
	frame->color_primaries = (enum AVColorPrimaries)p.primaries;
	frame->color_trc = (enum AVColorTransferCharacteristic)p.transfer;
	frame->colorspace = (enum AVColorSpace)p.space;
	return 0;
}

static void wrap_avcodec_flush_buffers(AVCodecContext *avctx)
{
	long handle = -1;

	pthread_mutex_lock(&sess_lock);
	struct ff_session *s = find_session_locked(avctx);

	if (s) {
		handle = s->handle;
		s->drained = 0;
	}
	pthread_mutex_unlock(&sess_lock);
	if (handle >= 0) {
		gx_video_flush(handle);
		return;
	}
	real_avcodec_flush_buffers(avctx);
}

static void close_session_if_any(AVCodecContext *avctx)
{
	long handle = -1;

	if (!avctx)
		return;
	pthread_mutex_lock(&sess_lock);
	struct ff_session *s = find_session_locked(avctx);

	if (s) {
		handle = s->handle;
		s->ctx = NULL;
		s->handle = -1;
		s->drained = 0;
	}
	pthread_mutex_unlock(&sess_lock);
	if (handle >= 0)
		gx_video_close(handle);
}

static int wrap_avcodec_close(AVCodecContext *avctx)
{
	close_session_if_any(avctx);
	return real_avcodec_close(avctx);
}

static void wrap_avcodec_free_context(AVCodecContext **avctx)
{
	if (avctx && *avctx)
		close_session_if_any(*avctx);
	real_avcodec_free_context(avctx);
}

static int in_library(const void *addr, const char *needle)
{
	Dl_info info;

	return addr && dladdr(addr, &info) && info.dli_fname &&
	       strstr(info.dli_fname, needle) != NULL;
}

static void resolve_avutil_helpers(void)
{
	if (real_av_frame_unref && real_av_frame_get_buffer)
		return;
	void *avutil = dlopen("libavutil.so.57", RTLD_LAZY | RTLD_NOLOAD);

	if (!avutil)
		avutil = dlopen("libavutil.so.57", RTLD_LAZY | RTLD_LOCAL);
	if (!avutil)
		return;
	void *u = real_dlsym(avutil, "av_frame_unref");
	void *g = real_dlsym(avutil, "av_frame_get_buffer");

	if (in_library(u, "libavutil.so.57") && in_library(g, "libavutil.so.57")) {
		real_av_frame_unref = u;
		real_av_frame_get_buffer = g;
	}
}

void *dlsym(void *handle, const char *symbol)
{
	resolve_real_dlsym();
	void *sym = real_dlsym(handle, symbol);

	if (!sym || symbol[0] != 'a' || strncmp(symbol, "avcodec_", 8) != 0)
		return sym;
	if (!hw_enabled() || !in_library(sym, "libavcodec.so.59"))
		return sym;

	resolve_avutil_helpers();
	if (!real_av_frame_unref || !real_av_frame_get_buffer)
		return sym;
	if (!strcmp(symbol, "avcodec_open2")) {
		real_avcodec_open2 = sym;
		return wrap_avcodec_open2;
	}
	if (!strcmp(symbol, "avcodec_send_packet")) {
		real_avcodec_send_packet = sym;
		return wrap_avcodec_send_packet;
	}
	if (!strcmp(symbol, "avcodec_receive_frame")) {
		real_avcodec_receive_frame = sym;
		return wrap_avcodec_receive_frame;
	}
	if (!strcmp(symbol, "avcodec_flush_buffers")) {
		real_avcodec_flush_buffers = sym;
		return wrap_avcodec_flush_buffers;
	}
	if (!strcmp(symbol, "avcodec_close")) {
		real_avcodec_close = sym;
		return wrap_avcodec_close;
	}
	if (!strcmp(symbol, "avcodec_free_context")) {
		real_avcodec_free_context = sym;
		return wrap_avcodec_free_context;
	}
	return sym;
}
