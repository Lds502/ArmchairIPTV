Checks the C++ against your real Python code. `./run.sh /path/to/dopeiptv-clone /path/to/ArmchairIPTV` runs 132 store/privacy operations, 144 client cases, 755 catalogue cases, 900 Catalog-class and 900 guide scenarios and 700 network-client scenarios (about 41,000 calls against fake providers, a fake guide and a scripted server) and 18,528 watched/watch-later/followed-series operations (and, with the extra files below, the box, portal, Nerd and rewrite-rule cases, 600 box-network and 700 Stalker-network scenarios against scripted servers, 3,000 XML documents and the make_client scenarios) (the second path is optional; it is the folder with Armchair's `backend.py`) through both and prints the number of differences (both lines must end in `differences: 0`).
It needs g++ and python3 only. The folder `stubs/` replaces Qt's settings and the library's logging so the real files run on their own.

## Box, portal and Nerd cases

When the dopeiptv clone has `providers/{boxes,enigma2,tvheadend,hdhomerun,stalker}.py` and `core/{nerd,nerd_lists,hls_cap,channel_numbers,url_rewrite,nerd_check}.py`,
`run.sh` copies them in and also runs `make_box_cases.py`, `make_stalker_cases.py` and `make_nerd_cases.py` through the real Python and through
`run_box_cases`, `run_stalker_cases` and `run_nerd_cases`. The Nerd cases read a picon folder and an mpv.conf that `run.sh` writes under /tmp
(`/tmp/nerdpicons`, `/tmp/nerdconf`). Run it in more than one time zone (`TZ=America/New_York ./run.sh ...`): the Stalker dates depend on it.

## Rewrite-rule cases (needs PCRE2)

`run.sh` also builds `run_rewrite_cases` (it links PCRE2: `libpcre2-dev` on Debian/Ubuntu, `pcre2-devel` on Fedora; skipped with a note when the headers are missing)
and runs `make_rewrite_cases.py` (about 23,600 cases: patterns that compile, that do not, that are refused and why, replacement templates, and rules applied to addresses)
through the real `url_rewrite.py` and the C++. The comparison skips the cases Python's timed check calls "too slow" (that depends on the machine and the engine) and any
pattern using `\N{NAME}` (the C++ has no Unicode name table). The Python must be 3.13 for the texts to match.

## Guide cases (need the real `providers/epg.py`)

When the dopeiptv clone's `providers/epg.py` is the real one (it has `parse_xmltv`), `run.sh` copies it to the work folder as `epg_real.py` and runs:

- `make_xmltv_cases.py` (1,500 documents: every date form, offsets, DST-edge local times, gzip with several members or cut short, encodings, reruns, and torn or mangled XML) through
  `parse_xmltv` and through `run_xmltv_cases`. Success or failure, every channel's columns and the name map must be identical.
- `make_guideclass_cases.py` (300 scenarios) through the real `XmltvGuide` as Armchair's `TrimmedGuide` (`backend._xmltv_for`) and through `run_guideclass_cases`: a provider
  that serves or fails (a box's own guide, an M3U guide link, Xtream's xmltv.php, one or several links), a fake clock, loads and forced loads, restarts, damaged or missing cache and index files,
  Settings > Guide, and every lookup. The cache files' ages are made exact by setting their time to the fake clock after each step. The index file differs on purpose (the Python `.pkl`, the C++ `.armidx`): only that it exists is compared.
- `make_fetch_cases.py` (the guide fetcher queue, the artwork files, the guide link check) through the real `EpgFetcher`, `ArtCache` and `check_guide_link` and through `run_fetch_cases`.

`tests/test_guide_files.cpp` checks what only the C++ has: the index file (round trip, cut and damaged files) and a restart from it.

## Settings and model cases (need PCRE2)
`make_prefs_cases.py` / `run_py_prefs.py` / `run_prefs_cases.cpp`: the Settings rows and the helper functions of the real `prefs.py` (rows, steps, mpv options, audio, account and library lines, name tidying, channel order, surround pick).
`make_model_cases.py` / `run_py_model.py` / `run_model_cases.cpp`: the real `model.py` ChannelModel (with a stand-in for the Qt base class and a fake clock) against `core/channel_model.h`.
`core/prefs_data.h` is generated: `python3 tools/gen_prefs_data.py <app folder> > core/prefs_data.h`.
`make_player_cases.py` / `run_py_player.py` / `run_player_cases.cpp`: the small player helpers of `armchair.py` (the Python runner takes the functions out of the real file's source, so nothing is retyped).
`make_recommend_cases.py` / `run_py_recommend.py` / `run_recommend_cases.cpp`: the real `recommend.py` (Taste, ranking, MetaCache, MetaFetcher) against `core/recommend.h`.
`make_tmdb_cases.py` / `make_logos_cases.py` (and their `run_py_*`, `run_*_cases.cpp`): the real `tmdb.py` (with a made-up TMDB) and `logos.py` (on real folders made for each scenario).
