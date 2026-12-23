# PC wording for the message banks (data/mes_*.bin): every sentence that names a Wii Remote / Nunchuk control is
# rewritten for the PC scheme (programs/Recomp/docs/pc-controls-proposal.md) in the PAL languages (English in the
# US and GB slots, French, Italian, German, Spanish) and in Japanese (JP slot, shown by the NTSC-J game SDWJ18). The
# NTSC-U game SDWE18 has the PAL disc's banks.
#
# A bank is UTF-16BE text: "@label" entries separated by "\r\n--\r\n", each with up to seven language slots
# (JP, US, FR, IT, GE, SP, GB); lines inside a slot end in "\n", "[p]" starts a new page (vault
# entities/main-dol-layout, "Inputs by scene" / the message notes). The runtime replaces each `old` with `new` when the
# game asks for the text, as long as the actions it names have their first keyboard / mouse binding; with a gamepad or
# another binding it uses the sentences of generic.py.
# {W} {A} {S} {D} {Q} {E} are filled in at run time with the names of the keys at those positions on the player's
# keyboard (SDL key names, e.g. Z / Q on AZERTY), since the game reads keys by position.

WASD = '{W}/{A}/{S}/{D}'

RULES = {
    'mes_System_message': [
        # title (also redrawn as a picture: tools/pc_prompts/title.py)
        ('Press any button', 'Press Enter'),
        ('Appuyer sur un bouton', 'Appuyer sur Entrée'),
        ('Premi un pulsante', 'Premi Invio'),
        ('Bitte Knopf drücken', 'Bitte Enter drücken'),
        ('Pulsa un botón', 'Pulsa Intro'),
        # tutorial caption next to the B picture (now the mouse with its left button marked)
        ('and Pointer to Search', 'and aim to Search'),
        ('et pointeur pour fouiller ', 'et viser pour fouiller '),
        ('e punta per cercare', 'e mira per cercare'),
        ('+ Zeiger: suchen', '+ zielen: suchen'),
        ('y puntero para buscar', 'y apunta para buscar'),
        # gimmick captions next to the B picture: hold and move the pointer
        ('Pointer ↑↓', 'Drag ↑↓'), ('Pointeur ↑↓', 'Glisser ↑↓'), ('Puntatore ↑↓', 'Trascina ↑↓'),
        ('Zeiger ↑↓', 'Ziehen ↑↓'), ('Puntero ↑↓', 'Arrastra ↑↓'),
        ('Pointer ←→', 'Drag ←→'), ('Pointeur ←→', 'Glisser ←→'), ('Puntatore ←→', 'Trascina ←→'),
        ('Zeiger ←→', 'Ziehen ←→'), ('Puntero ←→', 'Arrastra ←→'),
        # creating a save file
        ('Please do not touch the \nPOWER Button or RESET.', 'Please do not close\nthe game.'),
        ('Ne touchez pas au bouton POWER \nni au bouton RESET.', 'Ne fermez pas le jeu.'),
        ('Non toccare il pulsante POWER o \nil pulsante RESET.', 'Non chiudere il gioco.'),
        ('Bitte betätige weder den POWER-Schalter \nnoch den RESET-Knopf.', 'Bitte beende das Spiel nicht.'),
        ('No toques el Botón POWER \nni el Botón RESET.', 'No cierres el juego.'),
        ('Ne touchez pas au bouton POWER.', 'Ne fermez pas le jeu.'),
        ('Non toccare il pulsante POWER.', 'Non chiudere il gioco.'),
        ('Bitte betätige nicht den\nPOWER-Schalter.', 'Bitte beende das\nSpiel nicht.'),
        # Japanese
        ('電源ボタンやリセットボタンに\nさわらないでください。', 'ゲームを終了しないでください。'),
        ('電源をきらないでください。', 'ゲームを終了しないでください。'),
        ('＋ポインターで探す', '＋マウスで探す'),
        ('ポインタ－\u3000↑↓', 'ドラッグ\u3000↑↓'),
        ('ポインタ－\u3000←→', 'ドラッグ\u3000←→'),
    ],
    'mes_No_Translate': [
        # saving (system messages)
        ('Please do not touch the\nPOWER Button or RESET.', 'Please do not close\nthe game.'),
        ('Please do not touch the \nPOWER Button or RESET.', 'Please do not close\nthe game.'),
        ('Please do not touch the\nPower Button or RESET.', 'Please do not close\nthe game.'),
        ('Ne touchez pas au bouton POWER ni au\nbouton RESET.', 'Ne fermez pas le jeu.'),
        ('Non toccare il pulsante POWER \no il pulsante RESET.', 'Non chiudere il gioco.'),
        ('Non toccare il pulsante POWER\n o il pulsante RESET.', 'Non chiudere il gioco.'),
        ('Bitte betätige weder den POWER-Schalter \nnoch den RESET-Knopf.', 'Bitte beende das Spiel nicht.'),
        ('Bitte betätige weder den POWER-Schalter\nnoch den RESET-Knopf.', 'Bitte beende das Spiel nicht.'),
        ('No toques el Botón POWER\nni el Botón RESET.', 'No cierres el juego.'),
        ('No toques el Botón POWER \nni el Botón RESET.', 'No cierres el juego.'),
        # Japanese
        ('電源ボタンやリセットボタンに\nさわらないでください。', 'ゲームを終了しないでください。'),
    ],
    'mes_Item': [
        # hints for the hidden New Game combinations
        ('Hold down the C Button\nand load a record...', 'Hold down Left Shift\nand load a record...'),
        ('Hold down the Z Button\nand load a record...', 'Hold down Left Ctrl\nand load a record...'),
        ('Maintenez le bouton C\nenfoncé pour charger un fichier...', 'Maintenez Maj gauche\nenfoncée pour charger un fichier...'),
        ('Maintenez le bouton Z\nenfoncé pour charger un fichier...', 'Maintenez Ctrl gauche\nenfoncée pour charger un fichier...'),
        ('Tieni premuto il pulsante C\n', 'Tieni premuto Maiusc sinistro\n'),
        ('Tieni premuto il pulsante Z\n', 'Tieni premuto Ctrl sinistro\n'),
        ('Halte den C-Knopf gedrückt\n', 'Halte Umschalt links gedrückt\n'),
        ('Halte den Z-Knopf gedrückt\n', 'Halte Strg links gedrückt\n'),
        ('Mantén pulsado el Botón C y\n', 'Mantén pulsado Mayús izq. y\n'),
        ('Mantén pulsado el Botón Z y\n', 'Mantén pulsado Ctrl izq. y\n'),
        # Japanese
        ('Ｃボタンを押しながら', '左Shiftキーを押しながら'),
        ('Zボタンを押しながら', '左Ctrlキーを押しながら'),
    ],
    'mes_Sign': [
        # *Moving Objects* (si_011)
        ('Hold the B Button and point at the screen\nwith the Wii Remote.',
         'Hold the left mouse button and point\nat the screen with the mouse.'),
        ('move it again simply by pressing the\nB Button.', 'move it again simply by clicking the\nleft mouse button.'),
        ("Maintenez le bouton B enfoncé et pointez\nl'écran avec la télécommande Wii.",
         "Maintenez le clic gauche et pointez\nl'écran avec la souris."),
        ("Maintenez le bouton B enfoncé et pointez\nl'écran avec la Wii Remote.",
         "Maintenez le clic gauche et pointez\nl'écran avec la souris."),
        ('pouvez le déplacer en appuyant\nsimplement sur le bouton B.', "pouvez le déplacer d'un simple\nclic gauche."),
        ('Tieni premuto il pulsante B\ne punta il telecomando Wii \nverso lo schermo.',
         'Tieni premuto il tasto sinistro\ne punta il mouse \nverso lo schermo.'),
        ('premendo il pulsante B.', 'con un clic sinistro.'),
        ('Halte den B-Knopf gedrückt und\nzeige mit der Wii-FB\nauf den Bildschirm.',
         'Halte die linke Maustaste gedrückt\nund zeige mit der Maus\nauf den Bildschirm.'),
        ('kannst du mit dem B-Knopf\nerneut verschieben.', 'kannst du per Linksklick\nerneut verschieben.'),
        ('Mantén pulsado el Botón B y apunta\na la pantalla con el mando de Wii.',
         'Mantén pulsado el botón izquierdo y apunta\na la pantalla con el ratón.'),
        ('Mantén pulsado el Botón B y apunta\na la pantalla con el Wii Remote.',
         'Mantén pulsado el botón izquierdo y apunta\na la pantalla con el ratón.'),
        ('puedes volver a moverlo pulsando\nel Botón B.', 'puedes volver a moverlo con un\nclic izquierdo.'),
        # *Attacking* (si_043)
        ('Press the B Button to attack.', 'Left-click or press F to attack.'),
        ('Appuyez sur le bouton B pour attaquer.', 'Faites un clic gauche pour attaquer.'),
        ('Premi il pulsante B per', 'Fai clic sinistro per'),
        ('Greife mit dem B-Knopf an.', 'Greife per Linksklick an.'),
        ('Pulsa el Botón B para atacar.', 'Haz clic izquierdo para atacar.'),
        # *Overall Map* (si_045)
        ('Press the + Button to open the Pause', 'Press Esc to open the Pause'),
        ('Appuyez sur le bouton + pour ouvrir', 'Appuyez sur Échap pour ouvrir'),
        ('Premi il pulsante + per aprire', 'Premi Esc per aprire'),
        ('Drücke den Plus-Knopf,', 'Drücke Esc,'),
        ('Pulsa el Botón + para abrir el menú', 'Pulsa Esc para abrir el menú'),
        # *Moving the Light* (si_046)
        ('Point the Wii Remote at the knob on the\nslider and hold the B Button to grab it.',
         'Point the mouse at the knob on the\nslider and hold the left button to grab it.'),
        ('Pointez la télécommande Wii vers le\nbouton de la barre de défilement et\nmaintenez le bouton B pour l\'attraper.',
         'Pointez la souris vers le\nbouton de la barre de défilement et\nmaintenez le clic gauche pour l\'attraper.'),
        ('Pointez la Wii Remote vers le bouton\nde la barre de défilement et maintenez\nle bouton B pour l\'attraper.',
         'Pointez la souris vers le bouton\nde la barre de défilement et maintenez\nle clic gauche pour l\'attraper.'),
        ('Punta il \ntelecomando Wii verso il pomello', 'Punta il \nmouse verso il pomello'),
        ('tieni premuto il\npulsante B per prenderlo.', 'tieni premuto il\ntasto sinistro per prenderlo.'),
        ('Zeige mit der Wii-FB auf den\n', 'Zeige mit der Maus auf den\n'),
        ('Nimm ihn mit dem B-Knopf\n', 'Nimm ihn mit der linken Maustaste\n'),
        ('Apunta al dispositivo con el mando de Wii\ny mantén pulsado el Botón B para agarrarlo',
         'Apunta al dispositivo con el ratón\ny mantén pulsado el botón izquierdo para agarrarlo'),
        ('Apunta al dispositivo con el Wii Remote\ny mantén pulsado el Botón B para agarrarlo',
         'Apunta al dispositivo con el ratón\ny mantén pulsado el botón izquierdo para agarrarlo'),
        # *Pillars* / *Rotating Pillars* (si_153, si_154)
        ('and press the B Button to grab it.', 'and left-click to grab it.'),
        ('press the B Button to grab it.', 'left-click to grab it.'),
        ("et appuyez sur le bouton B pour l'agripper.", "et faites un clic gauche pour l'agripper."),
        ('pilastro e premi il pulsante B\n', 'pilastro e fai clic sinistro\n'),
        ('Säule und packe ihn mit\ndem B-Knopf.', 'Säule und packe ihn\nper Linksklick.'),
        ('Acércate al asidero de un pilar y pulsa\nel Botón B para agarrarlo.',
         'Acércate al asidero de un pilar y haz\nclic izquierdo para agarrarlo.'),
        ('Move the Control Stick in the', 'Press ' + WASD + ' in the'),
        ('Déplacez le Stick directionnel dans la', 'Appuyez sur ' + WASD + ' dans la'),
        ('Muovi il Control Stick nella', 'Premi ' + WASD + ' nella'),
        ('Bewege den Control Stick\nin deine Blickrichtung', 'Drücke ' + WASD + '\nin deine Blickrichtung'),
        ('Bewege den Control Stick in die\nGegenrichtung', 'Drücke ' + WASD + ' in die\nGegenrichtung'),
        ('Mueve la palanca de control en la dirección', 'Pulsa ' + WASD + ' en la dirección'),
        # *Rotating the Stage* (si_206): D-pad left / right = Q / E or the arrow keys
        ('Walk over the spiral and press left or right\non the +Control Pad to rotate the stage',
         'Walk over the spiral and press {Q} or {E}\n(or ← / →) to rotate the stage'),
        ('Approchez-vous de la spirale et appuyez\nsur gauche ou droite sur la manette +',
         'Approchez-vous de la spirale et appuyez\nsur {Q} ou {E} (ou ← / →)'),
        ('Approchez-vous de la spirale et appuyez\nsur gauche ou droite sur la croix directionnelle',
         'Approchez-vous de la spirale et appuyez\nsur {Q} ou {E} (ou ← / →)'),
        ('Cammina sulla spirale e premi la\npulsantiera + a sinistra o a\ndestra per far ruotare la',
         'Cammina sulla spirale e premi\n{Q} o {E} (o ← / →)\nper far ruotare la'),
        ('Stufe mit dem Steuerkreuz um 90', 'Stufe mit {Q}/{E} (←/→) um 90'),
        ('Pasa por la espiral y pulsa izquierda o\nderecha en la cruz de control para girar',
         'Pasa por la espiral y pulsa {Q} o {E}\n(o ← / →) para girar'),
        # *Swinging Lamps* (si_301)
        ('Point at a lamp with the Wii Remote\nand hold the B Button to swing it.',
         'Point at a lamp with the mouse\nand hold the left button to swing it.'),
        ('Pointez une lampe avec la télécommande\nWii et maintenez le bouton B enfoncé',
         'Pointez une lampe avec la souris\net maintenez le clic gauche'),
        ('Pointez une lampe avec la Wii Remote\net maintenez le bouton B enfoncé',
         'Pointez une lampe avec la souris\net maintenez le clic gauche'),
        ('Punta col telecomando Wii verso\nuna lampada e tieni premuto il\npulsante B per farla oscillare.',
         'Punta col mouse verso\nuna lampada e tieni premuto il\ntasto sinistro per farla oscillare.'),
        ('Zeige mit der Wii-FB auf eine\n', 'Zeige mit der Maus auf eine\n'),
        ('den B-Knopf gedrückt.', 'die linke Maustaste gedrückt.'),
        ('Apunta a una lámpara con el mando de Wii\ny mantén pulsado el Botón B para moverla.',
         'Apunta a una lámpara con el ratón\ny mantén pulsado el botón izquierdo para moverla.'),
        ('Apunta a una lámpara con el Wii Remote\ny mantén pulsado el Botón B para moverla.',
         'Apunta a una lámpara con el ratón\ny mantén pulsado el botón izquierdo para moverla.'),
        # Japanese
        ('Bボタンを押しながら、\nポインターを画面に向けてみましょう。', 'マウスの左ボタンを押しながら、\n画面の中を指してみましょう。'),
        ('それ以降Bボタンをもう一度押すことで', 'それ以降もう一度左クリックすることで'),
        ('Bボタンを押すと攻撃する事ができます。', '左クリックで攻撃する事ができます。'),
        ('＋ボタンを押すと、ポーズ画面に入れます。', 'Escキーを押すと、ポーズ画面に入れます。'),
        ('スライダーのつまみ部分にポインターを合わせて、\nBボタンを押しながらリモコンを左右に動かすと、', 'スライダーのつまみ部分にマウスを合わせて、\n左ボタンを押しながら左右に動かすと、'),
        ('柱の取っ手に近づきBボタンで', '柱の取っ手に近づき左クリックで'),
        ('コントロールスティックを入れる事で', WASD + 'キーを押す事で'),
        ('コントロールスティックを入れると順回転', WASD + 'キーを押すと順回転'),
        ('コントロールスティックを入力すると', WASD + 'キーを押すと'),
        ('十字ボタンの左右を押すと、', '{Q}か{E}（←か→）を押すと、'),
        ('ランプをポイントしつつBボタンを押すと', 'ランプをマウスで指しつつ左クリックすると'),
    ],
}


def apply(text, rules, keys=None):
    """Apply the rules to a bank's text; returns (text, per-rule match counts)."""
    counts = []
    for old, new in rules:
        counts.append(text.count(old))
        text = text.replace(old, new)
    if keys:
        for k, v in keys.items():
            text = text.replace('{' + k + '}', v)
    return text, counts
