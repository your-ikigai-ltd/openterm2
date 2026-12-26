# openTerm2 starts nushell with its shell folder in XDG_DATA_DIRS. This puts your own back, and loads the rest.
if "OPENTERM2_DATA_DIRS" in $env {
  if ($env.OPENTERM2_DATA_DIRS | is-empty) { hide-env XDG_DATA_DIRS } else { $env.XDG_DATA_DIRS = $env.OPENTERM2_DATA_DIRS }
  hide-env OPENTERM2_DATA_DIRS
}
source ../../../integration.nu
