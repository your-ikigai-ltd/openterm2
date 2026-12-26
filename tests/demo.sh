#!/bin/bash
# Prints a bit of everything, for a look at how it is drawn.
printf '\e[1mBold\e[0m \e[3mItalic\e[0m \e[1;3mBoth\e[0m \e[2mFaint\e[0m \e[4mUnder\e[0m \e[4:2mDouble\e[0m \e[4:3mCurly\e[0m \e[4:4mDotted\e[0m \e[9mStrike\e[0m \e[7mInverse\e[0m\n'
for i in {0..15}; do printf '\e[48;5;%dm  ' $i; done; printf '\e[0m '
for i in {0..60}; do printf '\e[48;2;%d;%d;%dm ' $((255 - i * 4)) $((i * 4)) $((128 + i * 2)); done; printf '\e[0m\n'
printf 'Office fi -> != é ñ ü e\u0301 ß Ω Ж 你好世界 こんにちは 한국어 العربية\n'
printf '😀 🚀 ❤️ 👍 🎉 🐍 ✅ ⚠️  \ue0b0\ue0b2 \uf09b \ue702 ⠿⠛⠉ ▁▂▃▄▅▆▇█ ▏▎▍▌▋▊▉ ░▒▓ ▖▗▘▙▚▛▜▝▞▟\n'
printf '┌──┬──┐ ┏━━┳━━┓ ╔══╦══╗ ╭──┬──╮ ┍━━┯━━┑ ╒══╤══╕ ╓──╥──╖ ┄┄┄ ┅┅┅\n'
printf '│  │  │ ┃  ┃  ┃ ║  ║  ║ │  │  │ │  │  │ │  │  │ ║  ║  ║ ╱╲╳ ┆ ┇ ┊\n'
printf '├──┼──┤ ┣━━╋━━┫ ╠══╬══╣ ├──┼──┤ ┝━━┿━━┥ ╞══╪══╡ ╟──╫──╢ ╴╵╶╷ ╼╽╾╿\n'
printf '└──┴──┘ ┗━━┻━━┛ ╚══╩══╝ ╰──┴──╯ ┕━━┷━━┙ ╘══╧══╛ ╙──╨──╜\n'
printf '\e]8;;https://example.com\e\\a link\e]8;;\e\\ and https://example.com/path\n'
printf 'image: \e]1337;File=inline=1;height=6:%s\a after\n' "$(base64 -w0 "$1/build/demo.png")"
printf '\e[5 q'; read -r -t 30
