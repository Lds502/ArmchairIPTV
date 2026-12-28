"""Calls of the small player helpers in armchair.py: track labels, stream info rows, badges, recording names, which player, the decoder."""
import json, os, random
R = random.Random(int(os.environ.get("SEED", "3")))
N = int(os.environ.get("CASES", "3000"))
def num(): return R.choice([0, 1, 25, 25.0, 23.976, 29.97, 50, 59.94, 1920, 1080, 720, 576, 2160, 3840, 44100, 48000, 5.5, 0.0, 12345678, 4500000.5, 128000, 999999, 1000000, 8000])
def maybe(v, p=.85): return v if R.random() < p else R.choice([None, "", 0, False])
cases = []
for _ in range(N):
    k = R.random()
    if k < .15:
        t = {}
        for key, vals in (("lang", ["en", "eng", "DE", " fr ", "", None, "pt-BR", 5]), ("title", ["English", "Director's cut", "en", "EN", "", None, "  Commentary "]),
                          ("codec", ["ac3", "eac3", "h264", "", None, "dts"]), ("type", ["audio", "video", "sub", "audio", None]),
                          ("demux-channel-count", [2, 6, 8, 0, None, "6"]), ("demux-w", [1920, 720, 0, None]), ("demux-h", [1080, 576, 0, None])):
            if R.random() < .7: t[key] = R.choice(vals)
        cases.append(["track_label", t, R.randint(1, 5)])
    elif k < .25: cases.append(["record_name", R.choice(["BBC One HD", "  --Film: The End!--", "", "!!!", "Ärger mit Bob", "a" * 70, "x" * 59 + "!y", "x" * 60 + "!y", "UK|ITV 2 (HD)", "日本語", "a-b--c", "---"]), R.choice([1790000000.0, 1700000123.5, 86400.0, 1790003599.0])])
    elif k < .38:
        v = R.choice([None, {}, {"h": R.choice([0, 480, 576, 700, 699, 720, 1080, 1999, 2000, 2160, "1080", "x", None, 1080.7])}])
        cases.append(["make_badges", v, R.choice([None, 0, 1, 0.5, 1.4, 24, 23.976, 25, 29.97, 59.94, 30.5, "25", "x", 2.5, 3.5, 100]), R.choice([None, {}, {"channels": R.choice(["stereo", "5.1(side)", "mono", "7.1", "", None, "5.1"])}]), R.choice(["", "no", "vaapi", "nvdec"])])
    elif k < .43: cases.append(["choose_player", R.choice(["auto", "embed", "window", ""]), R.random() < .7, R.random() < .3])
    elif k < .47: cases.append(["snap_fps", R.choice([23.9, 23.976, 24.01, 25.2, 26.5, 29.9, 30.1, 49.5, 51, 59.9, 60.2, 12.25, 15.05, 10.5, 0.25, 33.35, 72.0])])
    elif k < .70:
        p = {}
        if R.random() < .8: p["video_params"] = R.choice([{}, {"w": num(), "h": num(), "pixelformat": R.choice(["yuv420p", "", None, "nv12"])}, {"w": 1920, "h": 1080}])
        if R.random() < .6: p["video_codec"] = R.choice(["h264 / H.264 / AVC", "hevc", "", None])
        if R.random() < .4: p["video_format"] = R.choice(["h264", "mpeg2video", ""])
        if R.random() < .7: p["container_fps"] = R.choice([0, 25, 23.976, 29.97, 50, None])
        if R.random() < .6: p["estimated_vf_fps"] = R.choice([0, 24.9, 12.0, 25.04, 59.9, 8, 30.5, None])
        if R.random() < .2: p["measured_fps"] = R.choice([25.1, 9, 50.5])
        if R.random() < .6: p["video_bitrate"] = R.choice([0, 500, 1500000, 800000.5, 999999.9, 5000, None, "x", -1, 1e6])
        if R.random() < .6: p["audio_codec_name"] = R.choice(["ac3", "aac", "", None, "mp2"])
        if R.random() < .6: p["audio_params"] = R.choice([{}, {"channels": "5.1(side)", "samplerate": 48000}, {"hr-channels": "stereo", "channels": "2", "samplerate": 44100}, {"samplerate": 22050.0}, {"channels": "mono"}])
        if R.random() < .5: p["audio_bitrate"] = R.choice([0, 128000, 384000.4, 1000, 64, None])
        if R.random() < .5: p["hwdec_current"] = R.choice(["no", "vaapi", "nvdec-copy", "", None])
        if R.random() < .5: p["hwdec_wanted"] = R.choice(["no", "vaapi", "", None, "auto"])
        if R.random() < .5: p["frame_drop_count"] = R.choice([0, 3, None, 12.0, 7])
        if R.random() < .5: p["decoder_frame_drop_count"] = R.choice([0, 2, None, 9])
        if R.random() < .5: p["demuxer_cache_duration"] = R.choice([0, 3.4, 20.5, 0.49, 0.5, 1.5, 2.5, None])
        if R.random() < .5: p["file_format"] = R.choice(["mpegts", "matroska,webm", "", None])
        cases.append(["stream_info_rows", p])
    elif k < .78: cases.append(["external_players", R.sample(["vlc", "flatpak", "mpv", "celluloid", "smplayer", "kodi"], R.randint(0, 6)), R.sample(["org.videolan.VLC", "other"], R.randint(0, 2))])
    elif k < .90: pass   # default_hwdec: the C++ app now has its own Hardware / Hardware (copy) / Software choices, so it no longer matches the Python app
    else:
        tl = []
        for _ in range(R.randint(0, 6)):
            t = {"type": R.choice(["audio", "video", "sub", "audio", "sub"]), "id": R.choice([1, 2, 3, 4, None, 0]), "selected": R.choice([True, False, None, 1, 0])}
            if R.random() < .7: t["lang"] = R.choice(["en", "de", "", None]); t["title"] = R.choice(["Main", "en", None])
            tl.append(t)
        if R.random() < .1: tl.append("junk")
        cases.append(["track_options", R.choice([tl, None]), R.choice(["audio", "video", "sub", "x"])])
json.dump(cases, open("__WORK__/player_cases.json", "w"))
print(len(cases), "cases")
