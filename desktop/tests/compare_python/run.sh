#!/usr/bin/env bash
# Usage: tests/compare_python/run.sh /path/to/your/dopeiptv-clone [/path/to/ArmchairIPTV]
#   first: the folder that contains the dopeiptv/ package; second (optional): the folder with Armchair's backend.py
# Runs the same operations through your real Python code and the C++ and compares them.
set -e
SRC="${1:?give the folder that contains dopeiptv/}"
APP="${2:-}"
HERE="$(cd "$(dirname "$0")" && pwd)"; ROOT="$HERE/../.."
WORK="${WORK:-/tmp/armchair-compare}"
rm -rf "$WORK"; mkdir -p "$WORK"
cp -r "$HERE/stubs/." "$WORK/"
cp "$SRC/dopeiptv/core/stores.py" "$SRC/dopeiptv/core/privacy.py" "$WORK/dopeiptv/core/"
cp "$SRC/dopeiptv/providers/client.py" "$WORK/dopeiptv/providers/"
# the real guide file (epg.py), when the clone has the real one: the XMLTV reader and the guide class are compared against it
EPG=0
if grep -q "def parse_xmltv" "$SRC/dopeiptv/providers/epg.py" 2>/dev/null; then EPG=1; cp "$SRC/dopeiptv/providers/epg.py" "$WORK/dopeiptv/providers/epg_real.py"; fi
# the box, portal and Nerd files, when the clone has them (they are tested only if all are there)
EXTRA=0
if [ -f "$SRC/dopeiptv/providers/stalker.py" ] && [ -f "$SRC/dopeiptv/core/nerd.py" ]; then
  EXTRA=1
  for f in boxes enigma2 tvheadend hdhomerun stalker; do cp "$SRC/dopeiptv/providers/$f.py" "$WORK/dopeiptv/providers/"; done
  for f in nerd nerd_lists hls_cap channel_numbers url_rewrite nerd_check; do cp "$SRC/dopeiptv/core/$f.py" "$WORK/dopeiptv/core/"; done
fi
for f in make_scenario run_py compare make_client_cases run_py_client compare_client make_catalog_cases run_py_catalog compare_catalog make_box_cases run_py_box compare_box make_stalker_cases run_py_stalker compare_stalker make_nerd_cases run_py_nerd compare_nerd make_rewrite_cases run_py_rewrite compare_rewrite make_watch_cases run_py_watch compare_watch make_catalogclass_cases run_py_catalogclass compare_catalogclass make_guide_cases run_py_guide compare_guide make_net_cases run_py_net compare_net make_plc_cases run_py_plc compare_plc make_mk_cases run_py_mk compare_mk make_boxnet_cases run_py_boxnet compare_boxnet make_stalkernet_cases run_py_stalkernet compare_stalkernet make_xml_cases run_py_xml compare_xml make_xmltv_cases run_py_xmltv compare_xmltv make_guideclass_cases run_py_guideclass compare_guideclass make_fetch_cases run_py_fetch compare_fetch make_prefs_cases run_py_prefs compare_prefs make_model_cases run_py_model compare_model make_player_cases run_py_player compare_player make_recommend_cases run_py_recommend compare_recommend make_tmdb_cases run_py_tmdb compare_tmdb make_logos_cases run_py_logos compare_logos make_library_cases run_py_library compare_library make_afr_cases compare_afr; do sed "s#__WORK__#$WORK#g; s#__BACKEND__#$APP#g" "$HERE/$f.py" > "$WORK/$f.py"; done
export TZ=Europe/London
g++ -std=c++17 -O1 -fsanitize=address,undefined -I"$ROOT" -o "$WORK/diff_stores" "$ROOT/tests/diff_stores.cpp"
g++ -std=c++17 -O1 -fsanitize=address,undefined -I"$ROOT" -o "$WORK/run_client" "$ROOT/tests/run_client_cases.cpp"
g++ -std=c++17 -O1 -fsanitize=address,undefined -I"$ROOT" -o "$WORK/run_catalog" "$ROOT/tests/run_catalog_cases.cpp"
g++ -std=c++17 -O1 -fsanitize=address,undefined -I"$ROOT" -o "$WORK/run_watch" "$ROOT/tests/run_watch_cases.cpp"
g++ -std=c++17 -O1 -fsanitize=address,undefined -I"$ROOT" -o "$WORK/run_catalogclass" "$ROOT/tests/run_catalogclass_cases.cpp"
g++ -std=c++17 -O1 -fsanitize=address,undefined -I"$ROOT" -o "$WORK/run_guide" "$ROOT/tests/run_guide_cases.cpp"
g++ -std=c++17 -O1 -fsanitize=address,undefined -I"$ROOT" -o "$WORK/run_net" "$ROOT/tests/run_net_cases.cpp"
g++ -std=c++17 -O1 -fsanitize=address,undefined -I"$ROOT" -o "$WORK/run_plc" "$ROOT/tests/run_plc_cases.cpp" -lz
g++ -std=c++17 -O1 -fsanitize=address,undefined -I"$ROOT" -o "$WORK/run_xmltv" "$ROOT/tests/run_xmltv_cases.cpp" -lz
g++ -std=c++17 -O1 -fsanitize=address,undefined -I"$ROOT" -o "$WORK/run_guideclass" "$ROOT/tests/run_guideclass_cases.cpp" -lz -lpthread
g++ -std=c++17 -O1 -fsanitize=address,undefined -I"$ROOT" -o "$WORK/run_fetch" "$ROOT/tests/run_fetch_cases.cpp" -lz -lpthread
g++ -std=c++17 -O1 -fsanitize=address,undefined -I"$ROOT" -o "$WORK/test_guide_files" "$ROOT/tests/test_guide_files.cpp" -lz
if [ "$EXTRA" = 1 ]; then
  g++ -std=c++17 -O1 -fsanitize=address,undefined -I"$ROOT" -o "$WORK/run_box" "$ROOT/tests/run_box_cases.cpp"
  g++ -std=c++17 -O1 -fsanitize=address,undefined -I"$ROOT" -o "$WORK/run_stalker" "$ROOT/tests/run_stalker_cases.cpp"
  g++ -std=c++17 -O1 -fsanitize=address,undefined -I"$ROOT" -o "$WORK/run_nerd" "$ROOT/tests/run_nerd_cases.cpp"
  g++ -std=c++17 -O1 -fsanitize=address,undefined -I"$ROOT" -o "$WORK/run_boxnet" "$ROOT/tests/run_boxnet_cases.cpp"
  g++ -std=c++17 -O1 -fsanitize=address,undefined -I"$ROOT" -o "$WORK/run_xml" "$ROOT/tests/run_xml_cases.cpp"
  g++ -std=c++17 -O1 -fsanitize=address,undefined -I"$ROOT" -o "$WORK/run_stalkernet" "$ROOT/tests/run_stalkernet_cases.cpp"
  # the rewrite rules need PCRE2 (libpcre2-dev / pcre2-devel); skipped without it
  REWRITE=0
  if echo '#include <pcre2.h>' | g++ -x c++ -DPCRE2_CODE_UNIT_WIDTH=8 -fsyntax-only - 2>/dev/null; then
    REWRITE=1
    g++ -std=c++17 -O1 -fsanitize=address,undefined -I"$ROOT" -o "$WORK/run_rewrite" "$ROOT/tests/run_rewrite_cases.cpp" -lpcre2-8
    g++ -std=c++17 -O1 -fsanitize=address,undefined -I"$ROOT" -o "$WORK/run_mk" "$ROOT/tests/run_mk_cases.cpp" -lpcre2-8
    g++ -std=c++17 -O1 -fsanitize=address,undefined -I"$ROOT" -o "$WORK/run_model" "$ROOT/tests/run_model_cases.cpp" -lpcre2-8
    g++ -std=c++17 -O1 -fsanitize=address,undefined -I"$ROOT" -o "$WORK/run_recommend" "$ROOT/tests/run_recommend_cases.cpp" -lpcre2-8 -lpthread
    g++ -std=c++17 -O1 -fsanitize=address,undefined -I"$ROOT" -o "$WORK/run_tmdb" "$ROOT/tests/run_tmdb_cases.cpp" -lpcre2-8
    g++ -std=c++17 -O1 -fsanitize=address,undefined -I"$ROOT" -o "$WORK/run_logos" "$ROOT/tests/run_logos_cases.cpp" -lpcre2-8
    g++ -std=c++17 -O1 -fsanitize=address,undefined -I"$ROOT" -o "$WORK/run_afr" "$ROOT/tests/run_afr_cases.cpp"
    g++ -std=c++17 -O1 -fsanitize=address,undefined -I"$ROOT" -o "$WORK/run_library" "$ROOT/tests/run_library_cases.cpp" -lpcre2-8
    g++ -std=c++17 -O1 -fsanitize=address,undefined -I"$ROOT" -o "$WORK/run_player" "$ROOT/tests/run_player_cases.cpp"
    g++ -std=c++17 -O1 -fsanitize=address,undefined -I"$ROOT" -o "$WORK/run_prefs" "$ROOT/tests/run_prefs_cases.cpp" -lpcre2-8
  fi
fi
cd "$WORK"
./test_guide_files
python3 make_scenario.py; python3 run_py.py scenario.json > py_out.json; ./diff_stores scenario.json > cpp_out.json; python3 compare.py
python3 make_client_cases.py; python3 run_py_client.py client_cases.json > py_client.json; ./run_client client_cases.json > cpp_client.json; python3 compare_client.py
if [ "$EPG" = 1 ]; then python3 make_xmltv_cases.py >/dev/null; python3 -I run_py_xmltv.py xmltv_cases.json > py_xmltv.json; ./run_xmltv xmltv_cases.json > cpp_xmltv.json; python3 compare_xmltv.py; else echo "(XMLTV reader cases skipped: the clone's providers/epg.py is missing)"; fi
python3 make_watch_cases.py >/dev/null; python3 -I run_py_watch.py watch_cases.json > py_watch.json; ./run_watch watch_cases.json > cpp_watch.json; python3 compare_watch.py
if [ -n "$APP" ]; then
  python3 make_catalog_cases.py; python3 run_py_catalog.py catalog_cases.json > py_catalog.json; ./run_catalog catalog_cases.json > cpp_catalog.json; python3 compare_catalog.py
  python3 make_catalogclass_cases.py >/dev/null; python3 -I run_py_catalogclass.py catalogclass_cases.json > py_catalogclass.json; ./run_catalogclass catalogclass_cases.json > cpp_catalogclass.json; python3 compare_catalogclass.py
  python3 make_guide_cases.py >/dev/null; python3 -I run_py_guide.py guide_cases.json > py_guide.json; ./run_guide guide_cases.json > cpp_guide.json; python3 compare_guide.py
  # the provider clients: Xtream (with its list files on disk) and M3U, against a scripted server; the cases use /tmp/cc_py_net, /tmp/cc_cpp_net and /tmp/cc_m3u
  python3 make_net_cases.py >/dev/null; python3 -I run_py_net.py net_cases.json > py_net.json 2>/dev/null; ./run_net net_cases.json > cpp_net.json 2>/dev/null; python3 compare_net.py
  # the saved copy of a source's lists (gzip files, age limit, renewal), against playlistcache.CachedClient
  python3 make_plc_cases.py >/dev/null; python3 -I run_py_plc.py plc_cases.json > py_plc.json 2>/dev/null; ./run_plc plc_cases.json > cpp_plc.json 2>/dev/null; python3 compare_plc.py
  # the saved-guide helpers of backend.py: the fetcher queue, the artwork files, the guide link check (these need only backend.py)
  python3 make_fetch_cases.py >/dev/null; python3 -I run_py_fetch.py fetch_cases.json > py_fetch.json 2>/dev/null; ./run_fetch fetch_cases.json > cpp_fetch.json 2>/dev/null; python3 compare_fetch.py
  if [ "$EPG" = 1 ]; then
    # the guide class (cache files, restarts, damaged files, the clock, Settings > Guide) against the real XmltvGuide with Armchair's TrimmedGuide
    python3 make_guideclass_cases.py >/dev/null; python3 -I run_py_guideclass.py guideclass_cases.json > py_guideclass.json 2>/dev/null; ./run_guideclass guideclass_cases.json > cpp_guideclass.json 2>/dev/null; python3 compare_guideclass.py
  fi
else
  echo "(catalog cases skipped: give the folder with backend.py as the second argument)"
fi
if [ "$EXTRA" = 1 ]; then
  python3 make_box_cases.py >/dev/null; python3 -I run_py_box.py box_cases.json > py_box.json; ./run_box box_cases.json > cpp_box.json; python3 compare_box.py
  python3 make_stalker_cases.py >/dev/null; python3 -I run_py_stalker.py stalker_cases.json > py_stalker.json; ./run_stalker stalker_cases.json > cpp_stalker.json; python3 compare_stalker.py
  # files the Nerd cases read: a picon folder and an mpv.conf (the cases name /tmp/nerdpicons and /tmp/nerdconf)
  rm -rf /tmp/nerdpicons /tmp/nerdconf; mkdir -p /tmp/nerdpicons/dir.png /tmp/nerdconf
  for f in 1_0_19_283D_3FB_1_C00000_0_0_0.png itv.PNG channel4hd.jpg uni.webp skynews.svg bbcone.png nope.txt .hidden.png noext; do : > "/tmp/nerdpicons/$f"; done
  ln -s /nonexistent /tmp/nerdpicons/broken.png
  printf 'hwdec=vaapi\n# c\nvolume=30\n[hq]\nx=1\nvo=gpu\ncache = "yes"\n' > /tmp/nerdconf/mpv.conf
  # the box clients (Tvheadend, Enigma2, HDHomeRun) against a scripted box with login, and the XML reader against ElementTree
  python3 make_boxnet_cases.py >/dev/null; python3 -I run_py_boxnet.py boxnet_cases.json > py_boxnet.json 2>/dev/null; ./run_boxnet boxnet_cases.json > cpp_boxnet.json 2>/dev/null; python3 compare_boxnet.py
  python3 make_stalkernet_cases.py >/dev/null 2>&1; python3 -I run_py_stalkernet.py stalkernet_cases.json > py_stalkernet.json 2>/dev/null; ./run_stalkernet stalkernet_cases.json > cpp_stalkernet.json 2>/dev/null; python3 compare_stalkernet.py
  python3 make_xml_cases.py >/dev/null; python3 -I run_py_xml.py xml_cases.json > py_xml.json; ./run_xml xml_cases.json > cpp_xml.json 2>/dev/null; python3 compare_xml.py
  python3 make_nerd_cases.py >/dev/null; python3 -I run_py_nerd.py nerd_cases.json > py_nerd.json; ./run_nerd nerd_cases.json > cpp_nerd.json; python3 compare_nerd.py
  if [ "$REWRITE" = 1 ]; then
    python3 make_rewrite_cases.py >/dev/null; python3 -I -W ignore run_py_rewrite.py rewrite_cases.json > py_rewrite.json; ./run_rewrite rewrite_cases.json > cpp_rewrite.json; python3 compare_rewrite.py
    # make_client: the client chosen for a playlist, the Nerd page's user agent / headers / proxy on its connection, rewrite rules, udpxy, picons
    # Settings rows, what each choice means for mpv, the lines Settings shows, name tidying (prefs.py)
    python3 make_prefs_cases.py >/dev/null; python3 -I run_py_prefs.py prefs_cases.json > py_prefs.json; ./run_prefs prefs_cases.json > cpp_prefs.json; python3 compare_prefs.py
    # the channel grid's model (model.py): guides arriving, days, catch-up, batching, a moving clock
    python3 make_model_cases.py >/dev/null; python3 -I run_py_model.py model_cases.json > py_model.json; ./run_model model_cases.json > cpp_model.json; python3 compare_model.py
    # the player's small helpers in armchair.py (track labels, stream info, badges, recording names, decoder choice, external players)
    python3 make_player_cases.py >/dev/null; python3 -I run_py_player.py player_cases.json > py_player.json; ./run_player player_cases.json > cpp_player.json; python3 compare_player.py
    # recommendations (recommend.py): the viewing memory, profile and ranking, the metadata cache and its fetcher
    python3 make_recommend_cases.py >/dev/null; python3 -I run_py_recommend.py recommend_cases.json > py_recommend.json; ./run_recommend recommend_cases.json > cpp_recommend.json; python3 compare_recommend.py
    # TMDB (tmdb.py): provider names to search titles, merging, the client with its disk cache; channel logos from a folder (logos.py)
    python3 make_tmdb_cases.py >/dev/null; python3 -I run_py_tmdb.py tmdb_cases.json > py_tmdb.json; ./run_tmdb tmdb_cases.json > cpp_tmdb.json; python3 compare_tmdb.py
    python3 make_logos_cases.py >/dev/null; python3 -I run_py_logos.py logos_cases.json > py_logos.json; ./run_logos logos_cases.json > cpp_logos.json; python3 compare_logos.py
    python3 make_library_cases.py >/dev/null; python3 -I run_py_library.py library_cases.json > py_library.json; ./run_library library_cases.json > cpp_library.json; python3 compare_library.py
    # refresh-rate matching (afr.py): the parsers for each desktop tool, mode choice, switching and restoring
    python3 make_afr_cases.py >/dev/null; ./run_afr afr_cases.json > cpp_afr.json; python3 compare_afr.py
    python3 make_mk_cases.py >/dev/null; python3 -I run_py_mk.py mk_cases.json > py_mk.json 2>/dev/null; ./run_mk mk_cases.json > cpp_mk.json 2>/dev/null; python3 compare_mk.py
  else
    echo "(rewrite-rule cases skipped: PCRE2 headers not found - install libpcre2-dev / pcre2-devel)"
  fi
else
  echo "(box, portal and Nerd cases skipped: the clone has no providers/stalker.py or core/nerd.py)"
fi
