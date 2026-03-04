#include "encoder.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <stdexcept>
#include <string>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/cpu.h>
#include <libavutil/error.h>
#include <libavutil/opt.h>
}

namespace {

std::string avErrorToString(int err) {
    char buf[AV_ERROR_MAX_STRING_SIZE] = {0};
    av_strerror(err, buf, sizeof(buf));
    return std::string(buf);
}

void checkAvError(int err, const std::string& context) {
    if (err < 0) {
        throw std::runtime_error(context + ": " + avErrorToString(err));
    }
}

const AVCodec* findPreferredAv1Encoder() {
    const AVCodec* codec = avcodec_find_encoder_by_name("libsvtav1");
    if (codec != nullptr) return codec;

    codec = avcodec_find_encoder_by_name("libaom-av1");
    if (codec != nullptr) return codec;

    return avcodec_find_encoder(AV_CODEC_ID_AV1);
}

int mapQuantStepToCrf(int quant_step) {
    const int clamped_q = std::clamp(quant_step, 1, 63);
    return std::clamp(20 + clamped_q, 21, 55);
}

std::string normalizeProfile(std::string profile) {
    for (char& c : profile) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    if (profile != "fast" && profile != "balanced" && profile != "quality") {
        throw std::runtime_error("Invalid profile: " + profile + " (expected fast|balanced|quality)");
    }
    return profile;
}

int mapCrfByProfile(int base_crf, const std::string& profile) {
    if (profile == "fast") {
        return std::min(63, base_crf + 6);
    }
    if (profile == "quality") {
        return std::max(0, base_crf - 6);
    }
    return base_crf;
}

void setEncoderSpeedOptions(const AVCodec* codec,
                            AVDictionary** codec_opts,
                            int crf,
                            const std::string& profile) {
    av_dict_set(codec_opts, "crf", std::to_string(crf).c_str(), 0);

    if (codec != nullptr && codec->name != nullptr && std::string(codec->name) == "libsvtav1") {
        const char* preset = "8";
        if (profile == "fast") preset = "12";
        if (profile == "quality") preset = "4";

        av_dict_set(codec_opts, "preset", preset, 0);
        av_dict_set(codec_opts, "tune", "0", 0);
        return;
    }

    const char* cpu_used = "8";
    const char* lag_in_frames = "0";
    const char* auto_alt_ref = "0";

    if (profile == "fast") {
        cpu_used = "8";
    } else if (profile == "quality") {
        cpu_used = "4";
        lag_in_frames = "16";
        auto_alt_ref = "1";
    }

    av_dict_set(codec_opts, "cpu-used", cpu_used, 0);
    av_dict_set(codec_opts, "row-mt", "1", 0);
    av_dict_set(codec_opts, "usage", profile == "quality" ? "good" : "realtime", 0);
    av_dict_set(codec_opts, "lag-in-frames", lag_in_frames, 0);
    av_dict_set(codec_opts, "auto-alt-ref", auto_alt_ref, 0);
    av_dict_set(codec_opts, "b", "0", 0);
}

void writeEncodedPackets(AVCodecContext* enc_ctx,
                         AVFormatContext* out_fmt_ctx,
                         AVStream* out_stream,
                         AVPacket* out_packet) {
    while (true) {
        const int ret = avcodec_receive_packet(enc_ctx, out_packet);
        if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) {
            break;
        }
        checkAvError(ret, "avcodec_receive_packet");
        av_packet_rescale_ts(out_packet, enc_ctx->time_base, out_stream->time_base);
        out_packet->stream_index = out_stream->index;
        checkAvError(av_interleaved_write_frame(out_fmt_ctx, out_packet), "av_interleaved_write_frame");
        av_packet_unref(out_packet);
    }
}

void transcodeY4MToWebMAv1(const std::string& input_file,
                           const std::string& output_file,
                           int quant_step,
                           const std::string& profile) {
    AVFormatContext* in_fmt_ctx = nullptr;
    AVCodecContext* dec_ctx = nullptr;
    AVFormatContext* out_fmt_ctx = nullptr;
    AVCodecContext* enc_ctx = nullptr;
    AVStream* out_stream = nullptr;
    AVPacket* in_packet = nullptr;
    AVPacket* out_packet = nullptr;
    AVFrame* dec_frame = nullptr;
    AVDictionary* codec_opts = nullptr;
    bool io_opened = false;
    int video_stream_index = -1;
    int64_t pts = 0;

    auto cleanup = [&]() {
        av_dict_free(&codec_opts);
        if (dec_frame) av_frame_free(&dec_frame);
        if (out_packet) av_packet_free(&out_packet);
        if (in_packet) av_packet_free(&in_packet);
        if (enc_ctx) avcodec_free_context(&enc_ctx);
        if (dec_ctx) avcodec_free_context(&dec_ctx);
        if (out_fmt_ctx) {
            if (io_opened) {
                avio_closep(&out_fmt_ctx->pb);
            }
            avformat_free_context(out_fmt_ctx);
        }
        if (in_fmt_ctx) avformat_close_input(&in_fmt_ctx);
    };

    try {
        checkAvError(avformat_open_input(&in_fmt_ctx, input_file.c_str(), nullptr, nullptr), "avformat_open_input");
        checkAvError(avformat_find_stream_info(in_fmt_ctx, nullptr), "avformat_find_stream_info");

        video_stream_index = av_find_best_stream(in_fmt_ctx, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
        if (video_stream_index < 0) {
            throw std::runtime_error("No video stream found in input");
        }

        AVStream* in_stream = in_fmt_ctx->streams[video_stream_index];
        const AVCodec* decoder = avcodec_find_decoder(in_stream->codecpar->codec_id);
        if (decoder == nullptr) {
            throw std::runtime_error("No decoder available for input video stream");
        }

        dec_ctx = avcodec_alloc_context3(decoder);
        if (dec_ctx == nullptr) {
            throw std::runtime_error("avcodec_alloc_context3 (decoder) failed");
        }
        checkAvError(avcodec_parameters_to_context(dec_ctx, in_stream->codecpar), "avcodec_parameters_to_context");
        checkAvError(avcodec_open2(dec_ctx, decoder, nullptr), "avcodec_open2 (decoder)");

        const AVCodec* encoder = findPreferredAv1Encoder();
        if (encoder == nullptr) {
            throw std::runtime_error("No AV1 encoder found in linked FFmpeg libraries");
        }

        checkAvError(avformat_alloc_output_context2(&out_fmt_ctx, nullptr, "webm", output_file.c_str()),
                     "avformat_alloc_output_context2");
        if (out_fmt_ctx == nullptr) {
            throw std::runtime_error("Cannot allocate output format context");
        }

        out_stream = avformat_new_stream(out_fmt_ctx, nullptr);
        if (out_stream == nullptr) {
            throw std::runtime_error("avformat_new_stream failed");
        }

        enc_ctx = avcodec_alloc_context3(encoder);
        if (enc_ctx == nullptr) {
            throw std::runtime_error("avcodec_alloc_context3 (encoder) failed");
        }

        AVRational fps = in_stream->avg_frame_rate;
        if (fps.num <= 0 || fps.den <= 0) {
            fps = AVRational{60, 1};
        }

        AVRational time_base = in_stream->time_base;
        if (time_base.num <= 0 || time_base.den <= 0) {
            time_base = AVRational{fps.den, fps.num};
        }

        enc_ctx->codec_id = encoder->id;
        enc_ctx->codec_type = AVMEDIA_TYPE_VIDEO;
        enc_ctx->pix_fmt = AV_PIX_FMT_YUV420P;
        enc_ctx->width = dec_ctx->width;
        enc_ctx->height = dec_ctx->height;
        enc_ctx->time_base = time_base;
        enc_ctx->framerate = fps;
        enc_ctx->gop_size = fps.num > 0 ? fps.num * 2 : 120;
        enc_ctx->max_b_frames = 0;
        enc_ctx->thread_count = std::max(1, av_cpu_count());

        if (profile == "fast") {
            enc_ctx->thread_count = std::max(2, enc_ctx->thread_count);
        } else if (profile == "quality") {
            enc_ctx->thread_count = std::max(1, enc_ctx->thread_count / 2);
        }

        if (out_fmt_ctx->oformat->flags & AVFMT_GLOBALHEADER) {
            enc_ctx->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
        }

        const int base_crf = mapQuantStepToCrf(quant_step);
        const int profile_crf = mapCrfByProfile(base_crf, profile);
        setEncoderSpeedOptions(encoder, &codec_opts, profile_crf, profile);
        checkAvError(avcodec_open2(enc_ctx, encoder, &codec_opts), "avcodec_open2 (encoder)");
        av_dict_free(&codec_opts);

        out_stream->time_base = enc_ctx->time_base;
        checkAvError(avcodec_parameters_from_context(out_stream->codecpar, enc_ctx),
                     "avcodec_parameters_from_context");

        if (!(out_fmt_ctx->oformat->flags & AVFMT_NOFILE)) {
            checkAvError(avio_open(&out_fmt_ctx->pb, output_file.c_str(), AVIO_FLAG_WRITE), "avio_open");
            io_opened = true;
        }

        checkAvError(avformat_write_header(out_fmt_ctx, nullptr), "avformat_write_header");

        in_packet = av_packet_alloc();
        out_packet = av_packet_alloc();
        dec_frame = av_frame_alloc();
        if (!in_packet || !out_packet || !dec_frame) {
            throw std::runtime_error("Failed to allocate AVPacket/AVFrame");
        }

        while (av_read_frame(in_fmt_ctx, in_packet) >= 0) {
            if (in_packet->stream_index != video_stream_index) {
                av_packet_unref(in_packet);
                continue;
            }

            checkAvError(avcodec_send_packet(dec_ctx, in_packet), "avcodec_send_packet");
            av_packet_unref(in_packet);

            while (true) {
                const int ret = avcodec_receive_frame(dec_ctx, dec_frame);
                if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) {
                    break;
                }
                checkAvError(ret, "avcodec_receive_frame");

                if (dec_frame->format != enc_ctx->pix_fmt ||
                    dec_frame->width != enc_ctx->width ||
                    dec_frame->height != enc_ctx->height) {
                    throw std::runtime_error("Input format mismatch: only YUV420P fixed-size input is supported");
                }

                dec_frame->pts = pts++;
                checkAvError(avcodec_send_frame(enc_ctx, dec_frame), "avcodec_send_frame");
                av_frame_unref(dec_frame);
                writeEncodedPackets(enc_ctx, out_fmt_ctx, out_stream, out_packet);
            }
        }

        checkAvError(avcodec_send_packet(dec_ctx, nullptr), "avcodec_send_packet (flush decoder)");
        while (true) {
            const int ret = avcodec_receive_frame(dec_ctx, dec_frame);
            if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) {
                break;
            }
            checkAvError(ret, "avcodec_receive_frame (flush decoder)");
            dec_frame->pts = pts++;
            checkAvError(avcodec_send_frame(enc_ctx, dec_frame), "avcodec_send_frame (flush decoder)");
            av_frame_unref(dec_frame);
            writeEncodedPackets(enc_ctx, out_fmt_ctx, out_stream, out_packet);
        }

        checkAvError(avcodec_send_frame(enc_ctx, nullptr), "avcodec_send_frame (flush encoder)");
        writeEncodedPackets(enc_ctx, out_fmt_ctx, out_stream, out_packet);
        checkAvError(av_write_trailer(out_fmt_ctx), "av_write_trailer");
    } catch (...) {
        cleanup();
        throw;
    }

    cleanup();
}

} // namespace

namespace encoder {

void encode(const std::string& input_file,
            const std::string& output_file,
            int quant_step,
            const std::string& profile) {
    if (quant_step < 1) {
        quant_step = 1;
    }
    if (quant_step > 63) {
        quant_step = 63;
    }

    const std::string normalized_profile = normalizeProfile(profile);
    transcodeY4MToWebMAv1(input_file, output_file, quant_step, normalized_profile);
}

} // namespace encoder
