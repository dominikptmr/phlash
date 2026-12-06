# phlash

Keyboard-driven macOS Spaces: caps lock becomes Hyper, and Hyper + key jumps
instantly (no animation) to whichever space an app is on.

Space switching uses
[InstantSpaceSwitcher](https://github.com/jurplel/InstantSpaceSwitcher) (MIT).

## Requirements

- macOS, cmake and the Xcode Command Line Tools
- System Settings → Desktop & Dock: turn off **Automatically rearrange Spaces
  based on most recent use**
- System Settings → Keyboard → Keyboard Shortcuts… → Modifier Keys: **Caps Lock**
  set to ⇪ Caps Lock
- No other caps lock remapper
- While phlash runs, caps lock acts as `hyper` and no longer toggles capital letters

## Install

1. Run `scripts/install.sh`. When `codesign` asks to use the `phlash-cert` key,
   click **Always Allow**.
2. System Settings → Privacy & Security → Accessibility: enable `phlash`.
3. Optional, to run `phlash` from terminal: add `~/.local/bin` to your PATH once
   ```
   echo 'export PATH="$HOME/.local/bin:$PATH"' >> ~/.zshrc
   ```

The install creates an empty `~/.config/phlash/config`.

## Quick start

Put this into `~/.config/phlash/config`:

```
# jump back and forth between the last two used apps
hyper : app back
# cycle through tabs
shift - hyper : tab next

# jump to Safari if open, press again to cycle through its tabs
hyper - s : app Safari
hyper - d : app Terminal
hyper - f : app Mail

# holding cmd while pressing an app shortcut cycles through the app's windows instead of its tabs
set app-window-mod cmd

# max duration in ms for a key press to count as a tap
set tap-ms 200
```

## Configuration

`~/.config/phlash/config`, one binding or setting per line:

- modifiers and the key are joined with `-`, spaces optional; the key comes
  last, `--` at the end is the minus key (`hyper - -`, `cmd--`)
- `#` starts a comment only at the beginning of a line
- phlash reloads the config on save; if it has errors, the log names the lines
  and the previous config stays active
- for app shortcuts use app names (system language specific) or bundle IDs
  (works on all system languages)
- to get app names of currently open apps: `~/.local/bin/phlash --list`
- to get an app's bundle ID: `osascript -e 'id of app "Calendar"'`

### Reference

```
<trigger> : <action>
set <setting> <value>

Triggers
hyper [- <mod> ...] - <key>   hold hyper (and mods), press key
[<mod> - ...] hyper           tap hyper while holding mods
<modifier>                    tap a modifier on its own

<mod>        cmd | opt | ctrl | shift
<modifier>   cmd | opt | ctrl | shift (either side), fn,
             lcmd | rcmd | lopt | ropt | lctrl | rctrl | lshift | rshift (one side)
<key>        what the key types in your layout, lowercase (s, ö, #, 1, -),
             a name (return, tab, space, delete, forwarddelete, escape,
             left, right, up, down, home, end, pageup, pagedown, f1 … f20)
             or a hex keycode for keys without one (0x0a)
<shortcut>   [<mod> - ...] <key>, e.g. cmd-t, ctrl-shift-tab

Actions
app <name> [| <name> ...]   first of these apps with an open window; again = next tab
app back                    last used app, at its last used window
desktop                     first space of this display without a fullscreen app
space back                  last used space
space cycle [prev]          next / previous space of this display, wrapping around
tab next | prev             tab of the app in focus
window next | prev          window of the app in focus, across spaces
key <shortcut>              type a shortcut into the app in focus
exec <command>              run a command with /bin/sh -c

Settings
set tab <shortcut>                                 next-tab shortcut for all apps (default: ctrl-tab)
set tab <shortcut> | none for <app> [| <app> ...]  override for these apps, none = off
set tap-ms <50-1000>                               max press time for a tap, in ms (default: 300)
set app-window-mod <mods> | none                   hyper - these - an app key cycles the windows of the line's apps (default: none)
```

## Usage

| Task | Command |
|---|---|
| Check config | `~/.local/bin/phlash --check` |
| List spaces and apps | `~/.local/bin/phlash --list` |
| Restart | `launchctl kickstart -k gui/$(id -u)/local.phlash` |
| Log | `tail -f ~/Library/Logs/phlash.log` |
| Debug log | see [Debug log](#debug-log) |
| Update | `git pull && scripts/install.sh` |
| Uninstall | `scripts/uninstall.sh` |

## Debug log

A terminal has no Accessibility permission, so let launchd start the debug copy:

```
launchctl bootout gui/$(id -u)/local.phlash
launchctl submit -l local.phlash.debug -o ~/Library/Logs/phlash-debug.log -e ~/Library/Logs/phlash-debug.log -- ~/.local/bin/phlash --debug
```

Afterwards, `launchctl remove local.phlash.debug` and `scripts/install.sh`.

## Troubleshooting

- **Shortcuts stopped working:** check the log. If something reset the caps
  lock mapping, phlash restores it within a second and logs it.
- **An app key does nothing:** the app has no open window (windows smaller than
  150 px don't count), or the name doesn't match `~/.local/bin/phlash --list`.
- **Accessibility is asked after every install:** allow `codesign` to use the
  `phlash-cert` key.
- **`already running`:** only one phlash can run; stop the background copy first
  with `launchctl bootout gui/$(id -u)/local.phlash`, start it again with
  `scripts/install.sh`.
- **Multiple displays:** instant switching only works on the display under the
  mouse pointer. With the pointer elsewhere, app keys use the macOS animation and
  space actions do nothing.

## License

MIT, see [LICENSE](LICENSE).
