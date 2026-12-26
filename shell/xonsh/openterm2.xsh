# openTerm2 starts xonsh with this folder in XONSHRC_DIR. This puts your own back, and loads the rest.
if 'OPENTERM2_XONSHRC_DIR' in ${...}:
    if $OPENTERM2_XONSHRC_DIR:
        $XONSHRC_DIR = $OPENTERM2_XONSHRC_DIR
    else:
        del $XONSHRC_DIR
    del $OPENTERM2_XONSHRC_DIR
    source @(__file__.rpartition('/')[0] + '/../integration.xsh')
