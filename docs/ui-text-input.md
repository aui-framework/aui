# Text input and input methods

A user does not always type text key by key. Accented letters, CJK, emoji and arbitrary Unicode characters come
through input methods: compose sequences, code point entry, emoji pickers, IME engines with candidate windows, and
dictation. [ATextField] and [ATextArea] support them out of the box. This page lists how each platform offers these
methods, which is handy when you test a text field by hand, and how a typeable view talks to the input method.

## What reaches a view

There are two ways text gets into a view:

- **Committed characters.** Ordinary typing, compose sequences, dead keys and code point entry end up as
  `onCharEntered(AChar)` calls, one per character (see [ui-input-events]). The view never sees the intermediate keys.
- **Composition (preedit).** A CJK IME first shows the text being composed inside the field, usually underlined,
  next to a candidate window. Only after the user picks a candidate the text is committed. Emoji pickers and dictation
  also commit through this channel.

![Pinyin composition in ATextField: underlined preedit and the candidate window](imgs/ime-pinyin-preedit.png)

AUI connects the focused typeable view to the platform's input method through [AImeConnection]. Text views implement
its `IClient` side (the base class [AAbstractTypeable] does it for [ATextField] and [ATextArea]); the platform
backend implements `IServer`. The client receives the preedit (`imePreedit`), the committed text (`imeCommit`), and
reports the caret rectangle (`imeCaretRect`) so the OS places the candidate window right below the caret. Password
fields do not expose their surrounding text to the input method.

## Linux

Input methods on Linux are provided by an IME framework, usually [IBus](https://github.com/ibus/ibus) (default on
GNOME) or [Fcitx5](https://fcitx-im.org) (common on KDE). AUI talks to them through `GtkIMContext` on the GTK backend
and through XIM on the X11 backend. For XIM, the framework is selected with the `XMODIFIERS` environment variable:

```bash
XMODIFIERS=@im=ibus ./my_app    # or @im=fcitx
```

| Method                | How to use                                                                                    |
|-----------------------|-----------------------------------------------------------------------------------------------|
| Compose key           | Assign a key in GNOME Settings → Keyboard → Compose Key (KDE: Keyboard → Key Bindings), then press it and type a sequence: ++"Compose"++, ++apostrophe++, ++e++ → `é` |
| Unicode code point    | ++ctrl+shift+u++, type the hex code, then ++space++ or ++enter++ (IBus and GTK)               |
| Emoji (GTK backend)   | ++ctrl+semicolon++ or ++ctrl+period++, or "Select Emoji" in the context menu of a text field  |
| Emoji (IBus)          | ++super+period++ or ++super+semicolon++ (Fedora 36 and older: ++ctrl+period++)                 |
| Emoji (KDE Plasma)    | ++meta+period++ opens the Emoji Selector                                                      |
| Chinese, Japanese, Korean | Install an engine (`ibus-libpinyin`, `fcitx5-chinese-addons`, `mozc`, `hangul`), switch to it with ++super+space++ and type; the composition is shown inline |
| Dictation             | GNOME voice typing, if enabled, types into the focused field                                  |

On the GTK backend, the emoji chooser is the native `GtkEmojiChooser`, opened at the caret:

![Select Emoji in the context menu of an AUI text field](imgs/gtk-select-emoji-menu.png)

![Native GTK emoji chooser in a multiline AUI text area](imgs/gtk-emoji-chooser.png)

An IME framework may offer its own emoji mode, which commits the emoji like any other composed text:

![Fcitx5 emoji mode in ATextField](imgs/ime-fcitx-emoji.png)

Dictation goes through the same path:

![GNOME voice typing into an AUI text field](imgs/gnome-voice-typing.png)

!!! tip

    The emoji and Unicode shortcuts are configurable and differ between IBus versions and desktops. If one does not
    work, check `ibus-setup` (Emoji tab) or the keyboard shortcuts of your desktop. On a Cyrillic layout, ++meta+period++
    in KDE may not fire, because the key does not produce a period there.

## Windows

| Method                | How to use                                                                                     |
|-----------------------|------------------------------------------------------------------------------------------------|
| Emoji and symbols     | ++win+period++ or ++win+semicolon++ opens the emoji panel, which also has kaomoji and symbols  |
| Alt codes             | Hold ++alt++ and type a decimal code on the numeric keypad (Num Lock on): ++alt++ + `0233` → `é`. The digit row does not work |
| Unicode code point    | ++alt++ + ++num-plus++ + hex code on the keypad; works in some applications only and not for codes above `FFFF` |
| Compose key           | Not built in; [WinCompose](https://github.com/samhocevar/wincompose) adds one                  |
| Chinese, Japanese, Korean | Add a language with its Microsoft IME in Settings → Time & language, switch with ++win+space++ |

AUI talks to the IME through IMM32 (Text Services Framework IMEs support it as well). The field draws the composition
inline, and the IME opens its candidate window at the caret.

## macOS

| Method                | How to use                                                                                     |
|-----------------------|------------------------------------------------------------------------------------------------|
| Emoji and symbols     | ++fn+e++ (Globe+E) or ++ctrl+cmd+space++ opens the Character Viewer; its search accepts codes like `U+003F` |
| Accents               | Hold a letter key to get a popup with its accented variants                                    |
| Dead keys             | ++option+e++, then ++e++ → `é`                                                                  |
| Unicode code point    | Add the "Unicode Hex Input" input source in System Settings → Keyboard → Input Sources, then hold ++option++ and type the hex code |
| Chinese, Japanese, Korean | Add the input source (Pinyin, Japanese, 2-Set Korean) and switch with ++ctrl+space++; the composition is shown inline |

AUI implements `NSTextInputClient` in its view. The field draws the composition (marked text) inline, and the input
source opens its candidate window at the caret.

## Testing input methods

UI tests simulate typing with `type("text")` (see [uitests-actions]), which commits characters directly and does not
go through an IME. To check composition, caret placement of the candidate window, and emoji pickers, try the methods
above in a running application; [agentic-development] describes how to run and inspect an application under development.
