# openTerm2 starts fish with its shell folder in XDG_DATA_DIRS. This puts your own back, and loads the rest.
if set -q OPENTERM2_DATA_DIRS
    if test -n "$OPENTERM2_DATA_DIRS"
        set -gx XDG_DATA_DIRS $OPENTERM2_DATA_DIRS
    else
        set -e XDG_DATA_DIRS
    end
    set -e OPENTERM2_DATA_DIRS
    source (dirname (status filename))/../../integration.fish
end
