#!/bin/bash
# Runs the tests, those of a group at the same time: tests/all.sh [GROUP...]. The groups are core, which also has everything
# in Cascabel, gnome, more, which are its longer tests, frames, which is about title bars, blur, which is what can be seen behind windows, tabs, which is the keyboard and tabs, and settings, which is the settings
# window of GTK 3 and Qt. Without one, all of them run. Two groups at the same time are too much for their waits.
cd "$(dirname "$0")/.."; logs=$(mktemp -d); failed=0
# Every test has a folder of its own for its pictures, build/shots/NAME.
run() { local name=$1; shift; mkdir -p "build/shots/$name"; OUT=$PWD/build/shots/$name "$@" > "$logs/$name" 2>&1 & jobs[$name]=$!; }
group() {
  local it; declare -gA jobs=()
  case $1 in
    core)
      run core tests/run.sh
      for it in panes closing drawing history settings sheets frame tabs; do run $it tests/session.sh tests/$it.sh; done
      KIT=gtk4 START_Y=200 run gtk4 tests/session.sh tests/toolkit.sh
      KIT=gtk3 START_Y=212 run gtk3 tests/session.sh tests/toolkit.sh
      KIT=qt6 run qt6 tests/session.sh tests/toolkit.sh ;;
    gnome)
      run gnome tests/gnome.sh
      run sharp tests/gnome.sh tests/gnome_sharp.py
      LIMIT=170 run features tests/gnome.sh tests/features.py
      run utilities tests/utilities.sh
      UI=gtk4 run settings-gtk4 tests/gnome.sh tests/gnome_settings.py
      UI=gtk4 run profiles-gtk4 tests/gnome.sh tests/gnome_profiles.py ;;
    more)
      LIMIT=80 run api tests/gnome.sh tests/api.py
      LIMIT=90 run menus tests/gnome.sh tests/menus.py
      LIMIT=90 run hotkey tests/gnome.sh tests/hotkey.py
      LIMIT=100 run web tests/gnome.sh tests/web.py
      LIMIT=120 run crash tests/gnome.sh tests/crash.py ;;
    frames)
      run entry tests/gnome.sh tests/entry.py
      LIMIT=85 run frame-gtk4 tests/gnome.sh tests/frame.py
      THEME=stock LIMIT=85 run frame-stock tests/gnome.sh tests/frame.py
      for it in gtk3 qt6; do LIMIT=85 GDK_BACKEND=wayland QT_QPA_PLATFORM=wayland OPENTERM2_UI=$it run frame-$it tests/gnome.sh tests/frame_own.py; done ;;
    blur)
      for it in gtk4 gtk3 qt6 cascabel; do LIMIT=85 GDK_BACKEND=wayland QT_QPA_PLATFORM=wayland OPENTERM2_UI=$it run blur-$it tests/gnome.sh tests/blur.py; done ;;
    tabs)
      for it in gtk4 gtk3 qt6 cascabel; do LIMIT=85 GDK_BACKEND=wayland QT_QPA_PLATFORM=wayland OPENTERM2_UI=$it run tabs-$it tests/gnome.sh tests/tabs.py; done ;;
    settings)
      for it in gtk3 qt6; do
        LIMIT=170 GDK_BACKEND=wayland QT_QPA_PLATFORM=wayland OPENTERM2_UI=$it run features-$it tests/gnome.sh tests/features.py
        UI=$it run settings-$it tests/gnome.sh tests/gnome_settings.py
        UI=$it run profiles-$it tests/gnome.sh tests/gnome_profiles.py
      done ;;
  esac
  for it in "${!jobs[@]}"; do
    if wait "${jobs[$it]}"; then echo "ok   $it"; else echo "FAIL $it"; failed=1; grep -E '^FAIL|FAILED|panicked|^Traceback|^[A-Za-z]*Error' "$logs/$it" | head; fi
  done
}
[ $# -gt 0 ] || set -- core gnome more frames blur tabs settings
for it in "$@"; do group "$it"; done
rm -rf "$logs"; exit $failed
