# zsh with this user's own settings, in a home folder that is thrown away.
source "$root/tests/lib.sh"
real=$HOME; export HOME=$OT_TEMP/home; mkdir -p "$HOME/.local"
# Copies of what is small, and links to large folders that a shell only reads. Whatever it writes goes to the new home.
for it in .zshrc .zshenv .zprofile .oh-my-zsh .dotfiles; do [ -e "$real/$it" ] && cp -rL "$real/$it" "$HOME/$it" 2>/dev/null; done
for it in .nvm .cargo .local/bin; do [ -e "$real/$it" ] && ln -s "$real/$it" "$HOME/$it"; done
for it in zsh starship.toml; do [ -e "$real/.config/$it" ] && cp -rL "$real/.config/$it" "$XDG_CONFIG_HOME/"; done
export XDG_DATA_HOME=$HOME/.local/share XDG_CACHE_HOME=$HOME/.cache XDG_STATE_HOME=$HOME/.local/state; unset HISTFILE
# Pasted lines should run here, which zsh otherwise leaves to the Return key.
echo 'unset zle_bracketed_paste' >> "$HOME/.zshrc"
unset ZDOTDIR; SETTLE=2.5
start --folder=/usr/share
type_in "echo \"\${ZDOTDIR-none}:\$OPENTERM2_ZDOTDIR:\$PWD\" > $OT_TEMP/a"
check_file "zsh has its own folder back" "$OT_TEMP/a" "none::/usr/share"
type_in "false"; type_in "cd /usr/lib"; type_in "echo hello"
say "key 74 64"; sleep 1.5; type_in "pwd > $OT_TEMP/b"
check_file "a tab starts in the folder that zsh reported" "$OT_TEMP/b" /usr/lib
say "key 31 64"; sleep 0.3; shot zsh
alive
