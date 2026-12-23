# The same sentences for any device and binding: the game's own wording with only the Wii names replaced. Used while a gamepad
# is in use or an action named in the sentence is not on its first keyboard / mouse binding (runtime/src/hle/lis/pc_prompts.cpp).
#   {grab} {pause} {c} {z} {left} {right}  the name of the input bound to the action ("F", "RT", "Square")
#   {move} {point}                         the movement keys or stick, the mouse or pointer stick, in the text's language
import re
import messages

# (language, pattern, replacement), in order.
SUBST = [
    ('en', r'the ?\n?B Button', '{grab}'), ('en', r'the \+ Button', '{pause}'), ('en', r'the C Button', '{c}'), ('en', r'the Z Button', '{z}'),
    ('en', r'the Wii Remote', '{point}'), ('en', r'Move the Control Stick', 'Use {move}'), ('en', r'press left or right\non the \+Control Pad', 'press {left}\nor {right}'),
    ('fr', r'le bouton B', '{grab}'), ('fr', r'le bouton \+', '{pause}'), ('fr', r'le bouton C', '{c}'), ('fr', r'le bouton Z', '{z}'),
    ('fr', r'la télécommande ?\n?Wii', '{point}'), ('fr', r'la Wii Remote', '{point}'), ('fr', r'Déplacez le Stick directionnel', 'Utilisez {move}'),
    ('fr', r'sur gauche ou droite sur la (manette \+|croix directionnelle)', 'sur {left} ou {right}'),
    ('it', r'il ?\n?pulsante B', '{grab}'), ('it', r'il pulsante \+', '{pause}'), ('it', r'il pulsante C', '{c}'), ('it', r'il pulsante Z', '{z}'),
    ('it', r'il ?\n?telecomando Wii', '{point}'), ('it', r'col telecomando Wii', 'con {point}'), ('it', r'Muovi il Control Stick', 'Usa {move}'),
    ('it', r'premi la\npulsantiera \+ a sinistra o a\ndestra', 'premi\n{left} o {right}'),
    ('ge', r'de[nm] B-Knopf', '{grab}'), ('ge', r'den Plus-Knopf', '{pause}'), ('ge', r'den C-Knopf', '{c}'), ('ge', r'den Z-Knopf', '{z}'),
    ('ge', r'der Wii-FB', '{point}'), ('ge', r'Bewege den Control Stick', 'Benutze {move}'), ('ge', r'dem Steuerkreuz', '{left}/{right}'),
    ('sp', r'el ?\n?Botón B', '{grab}'), ('sp', r'el Botón \+', '{pause}'), ('sp', r'el Botón C', '{c}'), ('sp', r'el Botón Z', '{z}'),
    ('sp', r'el mando de Wii', '{point}'), ('sp', r'el Wii Remote', '{point}'), ('sp', r'Mueve la palanca de control', 'Usa {move}'),
    ('sp', r'pulsa izquierda o\nderecha en la cruz de control', 'pulsa {left} o\n{right}'),
    ('jp', r'[BＢ]ボタン', '{grab}'), ('jp', r'＋ボタン', '{pause}'), ('jp', r'Ｃボタン', '{c}'), ('jp', r'[ZＺ]ボタン', '{z}'),
    ('jp', r'ポインターを画面に向けて', '{point}で画面を指して'), ('jp', r'ポインターを合わせて', '{point}を合わせて'), ('jp', r'リモコンを', ''), ('jp', r'ポインターで', '{point}で'),
    ('jp', r'コントロールスティックを入れ(る事で|ると順回転)', r'{move}を入れ\1'), ('jp', r'コントロールスティックを入力すると', '{move}を入力すると'), ('jp', r'十字ボタンの左右を押すと', '{left}か{right}を押すと'),
]
WII = re.compile(r'Wii|Botón [BCZ+]|[Bb]ott?one? |bouton [BCZ+]|pulsante [BCZ+]|-Knopf|Control Stick|Control Pad|Stick directionnel|palanca|B Button|[CZ+] Button|ボタン[^を]|リモコン|コントロール')


def generic(old, new):
    """The device-neutral sentence and its language, or (new, None) where the sentence names no control."""
    text, lang = old, None
    for code, pattern, by in SUBST:
        # A line break inside the name stays: after what is pointed with, before anything else.
        def put(m, by=by):
            new = m.expand(by)
            return new if '\n' not in m[0] or '\n' in new else new + '\n' if '{point}' in new else '\n' + new
        changed = re.sub(pattern, put, text)
        if changed != text:
            assert lang in (None, code), (old, lang, code)
            text, lang = changed, code
    return (text.replace('\n ', '\n'), lang) if lang else (new, None)


def table():
    """(bank, old, new for the first keyboard bindings, generic, language)"""
    rows = []
    for bank, rules in messages.RULES.items():
        for old, new in rules:
            text, lang = generic(old, new)
            if old in ('Press any button', 'Appuyer sur un bouton', 'Premi un pulsante', 'Bitte Knopf drücken', 'Pulsa un botón'):
                text, lang = old, 'title'
            rows.append((bank, old, new, text, lang))
    return rows


if __name__ == '__main__':
    import sys
    sys.stdout.reconfigure(encoding='utf-8')
    for bank, old, new, text, lang in table():
        if lang and lang != 'title':
            print(lang, repr(text), '   <<< LEFT' if WII.search(text) else '')
        elif not lang and re.search(r'\{|souris|mouse|Maus|ratón|マウス|clic|Esc|Shift', new):
            print('?? ', repr(old), '->', repr(new))
