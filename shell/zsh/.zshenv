# openTerm2 starts zsh with this folder as ZDOTDIR. This puts your own back, so zsh reads all of your files as usual.
if [[ -n ${OPENTERM2_ZDOTDIR+x} ]]; then
  export ZDOTDIR=$OPENTERM2_ZDOTDIR
  unset OPENTERM2_ZDOTDIR
else
  unset ZDOTDIR
fi
_ot_folder=${${(%):-%x}:A:h:h}
[[ -r ${ZDOTDIR-$HOME}/.zshenv ]] && source "${ZDOTDIR-$HOME}/.zshenv"
source "$_ot_folder/integration.zsh"
unset _ot_folder
