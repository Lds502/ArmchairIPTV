Small checks for the stage 29 helpers (run by hand; the paths inside point at /home/claude/armchair-linux for the Python):
  trailer_make.py + trailer_run.cpp : core/trailer.h against the Python _trailer_reason/_trailer_streams (47 cases, 0 differences)
  appicon_run.cpp                   : core/appicon.h against appicon.py (3,021 cases, 0 differences; cases made inline, see PORTING.md)
  gpumon_run.cpp                    : core/gpumon.h reading a fake amdgpu folder, compared with gpumon.py by eye
The refresh-rate code (core/afr.h) was checked against the Python app with 1,958 cases while porting (the scripts are gone from the tree).
