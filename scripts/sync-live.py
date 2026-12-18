#!/usr/bin/env python3
"""Update the running ZORIA checkout from a sibling checkout, keeping session settings."""
import argparse
from collections import Counter
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
# A component must arrive before anything which instantiates it (Quickshell watches the tree).
RETIRED_ACME = {
    "integrations/kate/CMakeLists.txt": "2e2646d202f80b432371f5d03f2f110af2b83da8eecdf125de2c037cdcff497c",
    "integrations/kate/acme.cpp": "5ce310498b2f130f8fc63d8d4cd5e9c95cabd3afce0cfddb323237be4eba7172",
    "integrations/kate/acme.json": "53692952e4472f2ad2436f27fac3f2512fb9d5df44c3c7780536ab5e81f68a74",
    "integrations/kate/test.cpp": "603fcee6460044ddfcd06c9f7d0cf821615d0bb338b3739e8458a0aee662b2f3",
    "scripts/kate-acme.sh": "528b564525c20da942e7101c4dc57bfbbc5bdb1a2d2f29b2c9874800205a2366",
    "components/AcmeSelection.qml": "176929b9f7b71ff9d79578120711efd009f60e4a3410a6575b496a3208e08fd3",
}
PREVIOUS_MIN_DIRECT = {
    "tools/apps/min.cpp": "780e5a833aaad8072780de14b99bc31e6a200bdd6ef43094338c8ba1992045ec",
    "tools/fs/zaiacfs.cpp": "37c12aa7c26fd3ad0b00c76358d9d20180ed21d8687c3aba410fcb080cae26aa",
    "tools/fs/plumber.hpp": "e80eabcf82ccc835034b7ae8b558c273195956934d8c6fd3e94634790ace921a",
    "scripts/build-apps.sh": "5b1e9a5bd6e48740d8e7f90768eeb1622502ef953972bdb7db3e267ffa45cb52",
}
PREVIOUS_MIN = {
    "modules/panels/NotesPanel.qml": "96220f28a72e5495ace17edb1773aa927782ee47e4971eb535b541667d079049",
    "modules/panels/StrataPanel.qml": "88519dcaab1256c763c1c207bd32bc58a67ee49c2860b2772aa0cb6edc3a3a55",
    "scripts/zaiac.fish": "66f05c61b0c1b7757b1e4daad934d9cd75adc2b89c784718cab4b31ec5a39b76",
    "integrations/fish/completions/zaiac.fish": "49b2b4ce8f2a37ccaa8e2d81a20b8ae965c07aae446e0534875408b1119f9725",
    "services/ZaiacFs.qml": "cc4775a985bd745d4122524eb8f9252d5fd270821e28c3f77b5579c50b268a13",
    "tools/fs/zaiacfs.cpp": "bc964958fd84544191cc87bc4f2d65a76b3b623710d72c53d0103da131e14e95",
    "tools/helper/install.cpp": "60a0c394ee346f53329803c667e4ca7523d2cf7372bdaafddcf5fd729df6efd7",
    "scripts/build-apps.sh": "7347aa3cfd4eb3b2cec698146f105b83714aa6e34319db459f06501a8d3f482b",
}
# Weles, the code editor (MIN until 2026-12-13; the min_* entries in the tables below are its earlier sources)
EDITOR_SOURCES = ["assets/app-icons/revish-weles.svg", "assets/app-icons/revish-weles-32.png",
                  "tools/apps/weles_tapp.hpp", "tools/apps/weles_secrets.hpp", "tools/apps/weles_accounts.hpp", "tools/apps/weles_tui.hpp",
                  "tools/apps/weles_vi.hpp", "tools/apps/weles_prompt.hpp", "tools/apps/weles_ai.hpp", "tools/apps/weles_settings.hpp", "tools/apps/weles_keys.hpp",
                  "tools/apps/weles_welcome.hpp", "tools/apps/weles_terminal.hpp", "tools/apps/weles_editor.hpp", "tools/apps/weles_lsp.hpp", "tools/apps/weles_palette.hpp", "tools/apps/weles_fs.hpp", "tools/apps/weles.cpp"]
PRESET_MEMORY = ["services/PresetMemory.js", "services/Settings.qml", "modules/settings/ChangesPage.qml"]
RABBIT_FILES = ["modules/desktop/HareSprite.qml", "modules/desktop/DesktopHare.qml"]
SIPHON_FILES = ["modules/panels/TimeField.qml", "modules/launcher/EverythingMenu.qml", "services/DownloadRange.js", "services/DownloadProgress.js", "services/Downloads.qml", "modules/panels/DownloadsPanel.qml",
                "modules/launcher/Launcher.qml", "modules/settings/settingsPages.js"]
MIN_FILES = EDITOR_SOURCES + ["tools/fs/plumber.hpp", "scripts/build-apps.sh", "integrations/applications/revish-weles.desktop", "tools/helper/install.cpp"]
FISH = ["scripts/zoria.fish", "integrations/fish/conf.d/zoria.fish", "integrations/fish/completions/zoria.fish"]
CLIP_FILES = ["scripts/clip-keeper.sh", "scripts/clipboard.sh", "services/Clipboard.qml"]
NOX_FILES = ["config/Config.qml", "services/Nox.qml", "services/Settings.qml", "tools/apps/nox.cpp",
             "tools/apps/nox_llm.hpp", "tools/apps/nox_sandbox.hpp", "tools/apps/nox_tools.hpp"]
FS_FILES = FISH + CLIP_FILES + ["tools/fs/plumber.hpp", "tools/fs/wires.hpp", "tools/fs/ninep.hpp", "tools/fs/zoriafs.cpp", "services/ZoriaFs.qml"]
DESKTOP_MENU = ["services/WorkspaceTerms.qml", "modules/desktop/hare.js", "modules/desktop/HareSprite.qml",
    "config/Config.qml", "services/Settings.qml", "services/Menus.qml",
    "modules/settings/DesktopMenuEditor.qml", "modules/settings/settingsPages.js",
    "modules/panels/SettingsPanel.qml", "modules/desktop/DesktopHints.qml", "modules/desktop/DesktopIcons.qml",
    "modules/desktop/DesktopHare.qml", "modules/desktop/ContextMenu.qml", "shell.qml"]
SONAR = ["services/Sonar.qml", "modules/settings/settingsPages.js", "modules/panels/NetPanel.qml"]
# The earlier scoped releases predate source commits. Accept only the exact shipped bytes.
DESKTOP_TERMINAL = """modules/bar/TaskViewport.qml modules/bar/DeskPanel.qml tools/helper/lamp.cpp tools/helper/main.cpp modules/desktop/HareCare.qml modules/desktop/terminal-alpha.frag modules/desktop/terminal-alpha.frag.qsb scripts/terminal-bin/lavalamp integrations/fish/conf.d/zoria.fish scripts/start-session.sh scripts/build-wayfire-deco.sh integrations/wayfire/revish-deco/dialog.hpp integrations/wayfire/revish-deco/revish-deco.cpp modules/desktop/WorkspacePty.qml
modules/desktop/WorkspaceTerminal.qml services/WorkspaceTerms.qml modules/settings/DesktopMenuEditor.qml modules/desktop/DesktopHare.qml
modules/desktop/DesktopIcons.qml services/Menus.qml modules/bar/TaskStrip.qml modules/dock/Dock.qml""".split()
LOGIN_FILES = ["scripts/start-session.sh", "scripts/session.sh"]
PREVIOUS_LAMP_FLAGS = {
    "services/Settings.qml": "529147c4f9abcb0397c8db60ce6b5eae1ad117c2a7d7ff41b3e2734786fb5ed2",
    "modules/settings/settingsPages.js": "d2544ec86ba18d7ff87c507196a9b634df75085f632df0dfe0633c15ad4be7e7",
    "tools/helper/lamp.cpp": "fdb860218061c60ed1d526c4507905785d2b3073eb4cdd8914174059c58ab42c",
}
PREVIOUS_RABBIT_CARD = {
    "modules/desktop/DesktopHare.qml": "df6654f8c213c3c5dcdc8c9666bc2a1e3352b939358296ea6d9adbaa581a4c1d",
    "modules/desktop/HareCare.qml": "f85eeba73560754978bef65c0c49c52e3354b3e180e5bfae14630b40b0e26ba6",
}
PREVIOUS_KATE_ACME = {
    "components/AcmeSelection.qml": "0e2b07b3561388f2112fd8bb77a5e32cd3aa13eb7a46cf14edcbf757de3e7816",
    "modules/panels/NotesPanel.qml": "60a46236bb6861edcc0d04a0117e934b18512d0a84aad3acb48fe25b461f3479",
    "modules/panels/StrataPanel.qml": "48bb286a2d8654d3354501e36e2a8400a1834a60af2f13df4352293c359a750b",
    "tools/fs/zaiacfs.cpp": "01021ca1ff4d1bc7b14fba63c3e2b95d20e1282e21c6bd713c660bc42b447357",
    "scripts/zaiac.fish": "f1cd25e55d306ef0bda093eb0b28935f67bd65233afa4cc103b306ccb797aca6",
    "integrations/fish/completions/zaiac.fish": "9ccdcf134c0e9739b654ab04e6e1404d95106ca2dd607b1e53c961004ec70e0a",
}
PREVIOUS_ACME = {
    "components/AcmeSelection.qml": "5964e027631067dda9a93ba11cdb97927a959430471f64cba15054f7578b0ae5",
    "tools/fs/zaiacfs.cpp": "191dfc1e477ee27d4c518bb546d8e44a9fa739330e16386c13b7ee1bd6012e5b",
    "services/ZaiacFs.qml": "cf6f38f8720012955b81158ff7527b8a12fcefdea169ef5b77e2adadd04f9686",
    "modules/panels/NotesPanel.qml": "23252c481c96847b82053dd2c88b81869128b59be0247e8528460dca0e70a168",
    "modules/panels/StrataPanel.qml": "ffa1a6d3029f4d963cad910075bc899231ccfd6b2dbc77bf58fec7cef20f0974",
}
PREVIOUS_IDLE = {
    "services/ZaiacFs.qml": "dc570fc36c8c8c00687bdacbe88a13efde82ae5e7347d9f6b87d18883b6884aa",
    "tools/fs/ninep.hpp": "b35dc13285cb31e62dc6eab272f96629251a7e1ec352db68e53549bca92e5d3a",
}
PREVIOUS_RULE_CONTROLS = {
    "tools/helper/lamp.cpp": "331e3050db765bcf925e6d3936b512bcb392a06536b55257d092075faa0fe1da",
    "tools/fs/wires.hpp": "449b8d45dff7277a76174fe8e2efd62581a07b658fb791b9e6c4b270201f2159",
    "tools/fs/zaiacfs.cpp": "d9e4804dc1273656d4dba1926252f974dc0c3791d161e0b1f98180cc8a50387f",
    "scripts/zaiac.fish": "18545bbfc1e54710cbcb1ebee1c009850a4bb371eaddedfd712264fc48fa9a4a",
    "integrations/fish/completions/zaiac.fish": "f8ce006861b7b655cd30e556626ff2f0e19b100eb3780eb3f443fc62c9ef2fca",
}
PREVIOUS_SESSION_RULES = {
    "tools/fs/wires.hpp": "c9a1d9f02a0f196da77096e01dc10d9399633212b4c64192cd751a873f9a4d8a",
    "tools/fs/zaiacfs.cpp": "34b906e9124e466d9a2f1e676ac533d756b349a6ed543420c24ab7310ab0b2fa",
    "scripts/zaiac.fish": "6771f92ea30e404722b7555c0f5c32e0ea735f3663a9ff322882f7d940c69ed4",
    "integrations/fish/completions/zaiac.fish": "04aa5b402e2e8cd00ef2d71316c257793bb87aba89d1c4e4c566b99715db68cf",
    "integrations/wayfire/revish-deco/revish-deco.cpp": "21a783a97992d7d8449f64aacbd72ffc0aa6f521a592a424e95c505b106da4c3",
    "scripts/build-wayfire-deco.sh": "71f26077ff6508d285ad1772970525228bb3ea3918e9931bf2c58919226aaf1d",
}
PREVIOUS_WIRES = {
    "tools/fs/ninep.hpp": "f722f3055a2a78857a20fe3436ec464a5e44687e81eb52ba997b573aa8ccd135",
    "tools/fs/zaiacfs.cpp": "499a043ccf3e43ae9741a707c864bc7c13ba99458134577fa5e6bccb570b467d",
    "scripts/zaiac.fish": "f9fb46e5795867d86ca2e6b56dde8a45190f9f541b51fe66f4c44dd816464600",
    "integrations/fish/completions/zaiac.fish": "0d1139f8391bf82d060a0e8131b60089cdd50ed3711f5879613449e5c04b7cde",
}
PREVIOUS_SFX = {
    "config/Config.qml": "5ffbe99a5dd6ee26a35358afd44a72f4bfbe80571ebad88f2c3dd220ce8dac96",
    "modules/admin/AdminPanel.qml": "2b108681315b03656e2c26669134a9c8a9193ea1ce2d8c9236b0b6f2010c2e88",
    "modules/bar/DeskPanel.qml": "12877d863e77b399211606490d89fcff8b677acf5336c9323d9b24886f07ad75",
    "modules/launcher/CommandCenter.qml": "2168ce085c7f39cc69fb4280e94c490c87d99f97aebdc5461ad100b80eb07acf",
    "modules/launcher/EverythingMenu.qml": "4a22d60462f32ada0ea59f8a94b48199e29d438bf1c581fdd0a063de39a25adf",
    "modules/launcher/Launcher.qml": "3787e4db63c16fce713227c2fdf5541ee7fddbe56a5215e7d3f45e2b6b538151",
    "modules/launcher/LookingGlassLauncher.qml": "8e5578619d51e7b244b6161c3991a5c5e7017ae20fe920aa7025fc9c6aa0288e",
    "modules/panels/FloatingPanel.qml": "8d7aecdc0e91442f51613bb835b9c6f216e09a28f0563f04ac4d59fe70aeaed7",
    "modules/panels/LocketPanel.qml": "d184ba5951f7531579ad68aa505d5b25ada808e82611d990100db242b35caac3",
    "modules/settings/AeroSettingRow.qml": "75c5cecbe2b1356c34dd5c0c58e2dcde54bcfa488b47d675b904e960011a49d3",
    "modules/settings/SettingRow.qml": "0ca0907162a087e8431265bd30f12243f36a17b8fcc9a8c17fd60e88a175f94c",
    "modules/settings/SettingSwitch.qml": "78a119e9a68cee8b5fa4a4360c2868c492effdc5978f7990061c46ef89f75289",
    "modules/settings/aeroPages.js": "cdcb35f35bc01b077af4573cfab8eb0c847701dd0a25ea016bc99b9620b2e8a5",
    "modules/settings/settingsPages.js": "e5840d5f0ee0e7401a38c52b2bcfc24658242cad1538558e398b916cc5a6e9ce",
    "modules/sidebar/ControlPrefs.qml": "515c4f9a453f0dc567eb63b7e455811b0795488b09e84b33408ce32215cb4a61",
    "modules/sidebar/LookingGlassControl.qml": "7685b2854a0b979fc6eaece792cb03a3d76fe6086a97154d9d004883ebf35ca7",
    "modules/sidebar/Sidebar.qml": "ab425ac4cd72e5d3f9ab7633912253ef6e9ae9468ac63a1158cd59f2c806b18a",
    "services/Notifs.qml": "3c4c34d65feee185d77f12605109b388d4897d09ee54936427a369cf8446b6ef",
    "services/Settings.qml": "46d6549c40ea072591353be4a5af282291199b5ca810ca8e42856f08bd517e44",
    "shell.qml": "1fd3712e601d7c492cbe20b0f2dd808c751dfe7c71ea9e95b0b7b657152afb19",
}
RETIRED_SFX = {
    "assets/sounds/alert.wav": "56dc905d119ec0a6a2f23fb974f6e6c37221e31e8cfe025938a793f50d2c1522",
    "assets/sounds/back.wav": "c794f62643e5c416a8fbb5104484d9b6d896c3d6e5ef34677b673e43cf0c7d40",
    "assets/sounds/close.wav": "74bd8cb2aaa6b12b144970939cd22791ff1869f94e166b54ea40dcab0e6d596c",
    "assets/sounds/enter.wav": "84d7dd31888dd1652e0a458724270ed3d71c05c7bfee7fa943016ec7b1b17654",
    "assets/sounds/key1.wav": "1033b72bab60104024fd7b510871ada2fb236fed34232e757e2021933771a0d1",
    "assets/sounds/key2.wav": "dae129f83a32f95a7ae1efd11c26222c4540706b0fc4d0c3aeecea0e6f607520",
    "assets/sounds/key3.wav": "211924a6e4727cf04ed20c672e1cc7c9c541efa8f7f7651ed9dc89346f75c40b",
    "assets/sounds/key4.wav": "a98498bca137394736c88148f7509bef8255b0d6e7cdec098f7c4c30d460404c",
    "assets/sounds/notify.wav": "cfd57551403ef1a7a24ed7bcab45acf791bef4f4d973c6abf54bcce73b448e5b",
    "assets/sounds/open.wav": "f9f4588ffd78bf60a56291057d58037af288b8f729606c07ae84284985f4153b",
    "assets/sounds/shutter.wav": "cd14cb565d0dc0d57d51b37e6a61329672b3c69ebbe07ae7373cee49beb18ce3",
    "assets/sounds/space.wav": "d73d5f7c7764047cca758bd1e148e8172b8f8576034026ad510c133030062bd5",
    "assets/sounds/toggle-off.wav": "62d5101d5bbaeb6a52c990346697367eaf8ca1093af3717260ee908d71b562b2",
    "assets/sounds/toggle-on.wav": "2de6c43a255ec856d97ed71842f93aed87ab4d88132ce9ad8f1ab72b2197e26e",
    "assets/sounds/workspace.wav": "95cd944e689b8acf70adcdadb27639c6352381c38155778a25bb38b417763fca",
}
# A live Quickshell may retain a module's previous QML type list during reload.
# Replace retired types in place before updating the QML that used them.
COMPAT_QML = {
    "components/TypingSounds.qml": "cb19da7e2439dcc0b6aba64acc40523465754b2bcdbf83e5c7d89678248c58d2",
    "services/Sounds.qml": "b8daae531c09c1ae10f03759bcd69e3c00b5e3eb34cb73d362f9e78df1fac04f",
    "services/sound/SoundBank.qml": "b7bf0d78521fe00b580ef25d03024120e783f039e4965d0c1df12e7a58bf608d",
}
PREVIOUS_FONTS = {
    "tools/helper/adapters/look.cpp": "1222dbb0177f4ca2d9923c988ebdecdf70295b6ea50f1f820e5ce5abc2e0676d",
    "tools/helper/adapters/apply.cpp": "5a8e5fdc9a3b4289a044a292abd3031c18111030dfe3b36bb366da22cd68661b",
    "services/Settings.qml": "ee6d5c05d62264196d188024e805c4de0065a5c7807418bf0d21afc503b3649c",
    "scripts/theme-apply.sh": "c3d2c882abf8cfdb72772066c57d5030ac94e3f24e42a6a23073650f8ef5394e",
}
PREVIOUS_DIALOGS = {
    "integrations/wayfire/revish-deco/revish-deco.cpp": "2885a6d012e45c8afca7e516c214b386e862fb9371d0554832cec07f4a7432ad",
    "tools/helper/profile.cpp": "b99e48ad69e997ea548b9078a5c2b50689a9e49ad25bd81b7df2e3a585d06ce4",
    "tools/helper/adapters/look.cpp": "664f0e60a06e9b0fcdb34a8cffbcd7b64989fa4c5586c04ae008e2e8b17a4410",
    "scripts/theme-apply.sh": "e546562663555ded769db8f51235dfc802d5c7f77877a943b3ed834330fe7e29",
}
PREVIOUS_PLUGINS = {
    "tools/helper/plugins.cpp": "445767e6932dc43e1d9af5a6f4d878cce1bc0b646a2ba5b6c28e0cc0c0ae01d5",
    "scripts/zaiac.fish": "a9e9f59e4985f46071b96abea2661f47f401766664b217eddc6f19719a0f6153",
    "integrations/fish/completions/zaiac.fish": "1d55b9ca63f1be52bc064b999787d57e26e2fb7998133668b851754244fd3dcd",
}
PREVIOUS_TOOLKITS = {
    "scripts/theme-apply.sh": "aa1d801cdfb2b10818bddd51d9986abcb31dc29c1c831a4123950817de092391",
    "services/Themes.qml": "7360f85a175c83218f4be8bd0d4ee74636d12a833f3ba8563dba1390f0030619",
    "tools/helper/adapters/look.hpp": "b1943b905628ab47740f454800371129df6b12c44dd71a20a2e13cfc93265907",
    "tools/helper/adapters/look.cpp": "e13c0a0e44399b740cd4bfd355e4de82126a4d711581bacaf3926371cb137ace",
    "tools/helper/adapters/apply.cpp": "a084fd375d33cd46931bb8a25e6d2cc6c7b863ffa47ea481e36a0c47ac16c088",
    "config/Config.qml": "d770c524f7e533450f91bd9f044bb60912d1a7cc0c5fa07477a2274b7fe7bd2a",
    "services/Settings.qml": "f402f42bb53c1705c6277725e1b1f234e9a7316bf07183a1c90398711ad0a228",
    "modules/settings/settingsPages.js": "0ac6d58eeabac30839065a8d5c9605ff1e7c2c7d0d7bc9c6587250ffcbc25bb1",
}
PREVIOUS_FEEDS = {
    "config/Config.qml": "01ddc4906b03c9fbec509835d2c68779e611b88fee9bd2567eef3b5775d6a11c",
    "services/Settings.qml": "96275b2ce3228732b582cb9392e793f2d1867330da69777ec26f08b36e3c8008",
    "services/Agenda.qml": "7101246579af2cc1f01808efa53bdb2433fad149a7f606e02b1b70b3842bd9d9",
    "modules/settings/settingsPages.js": "6ad329b6b2b37894ecc835b5c85044d33880591e6d73fafc52a0b100ec13824b",
    "modules/settings/SettingRow.qml": "f46ecc093ca7417308ade7af9a3f43545e1c753210292f413ce27eaefdddb4a9",
    "modules/bar/CalendarPopup.qml": "a219ac840e8e552908258cef518599be5851f67b624afc38ff08a50bc0a0d132",
    "shell.qml": "2e943a7f2d95b8e52b40dc3f47ac19d9ae8de0d80bc0baf71b7fe3411451edd6",
}
PREVIOUS_CLIP_IMAGES = {
    "modules/launcher/LookingGlassLauncher.qml": "7e3dda8f0897b23ca65806ec2eda3897243794bb7f553a2650f1b276c4238bd6",
    "modules/launcher/CommandCenter.qml": "a475e5ca87abb321de3ea639400b305545260e3f7b12b68bfa216e0bf78314d9",

    "scripts/clipboard.sh": "6235f41bcd67ff66ff2c7612dd2349a95b3b2bb22a9d31ae5e89935674a3ec7d",
    "services/Clipboard.qml": "46e592ed7aab77aaa9756a649b7577b0634fdf64b0cd647009998f17f25fdc95",
    "modules/launcher/Launcher.qml": "a0c8742415c61f563ecd7c1b6658314c9cb177204dafe613264a627ba9e57971",
    "tools/imaging/imaging.cpp": "8ef22a887abc4829ddb46ce37afac16386d17642617c7e3ff338a4155912daaa",
}
PREVIOUS_LOCK_ART = {
    "modules/help/AvatarCrop.qml": "b2bc69e16ab9b4cbf549792149e4dedab46eb1da1422fe4452d4bc3f0d06069a",
    "components/GhostScan.qml": "abe355e23cb518c226970dc6077e90d6df07aaab5b58972bb91eda9611e01706",
    "config/Config.qml": "b8db9ead7a3133d2ed28ce8d50db13811bfd2e14ae30e3e20024a99124cd020c",
    "services/Settings.qml": "db97b49e248a594e1fa355dad83661278d5e558d019db5279767f79826aaff05",
    "modules/settings/settingsPages.js": "6e1f2ff7faf742526768bd7593929b605d63bd0e9cd5aa90292f58c5f89eb9c3",
    "components/AvatarDisc.qml": "740ed654ff19f34d0fcbab2c4f931e58b41aa7c35bd67aecabfee59c6a110f82",
}
PREVIOUS_SCENES = {
    "shell.qml": "823b48d1f4d772e0db0dac93e625978588667726d3850a2202bf25669a6f1662",
    "config/Config.qml": "03b21d054847c8d51dc220990782d17109f5a718c5cd85dfff040fd813df3fa9",
    "services/Settings.qml": "fffcfb0a30bf0914eca9ba4049a497311e7ba1851a7e39905ca7a0dedce1d73d",
    "modules/settings/settingsPages.js": "bd133202624411352546cfcd75ac6fa2da8c9e022d2447bcc6ae6654e2f7b22f",
    "components/GhostScan.qml": "3f78b9cb68ab0798b6c469fe01a6073dc7f760b15ddc94ec071d4dcf05e7bb0c",
}
PREVIOUS_HARE = {
    "modules/desktop/DesktopHare.qml": "5284439d9bc42373cf493029c39cccb336df95fec7f8da7eb6f398a76299569f",
    "modules/desktop/HareSprite.qml": "f8fb03acbefe48360f230e62cf5eb4956b542596bf27349d28689596627b713b",
}
PREVIOUS_PIXEL_ART = {
    "tools/helper/lamp.cpp": "4845e9b164c256665a524844d7ccabd8519b3987052c0080d4919c92697efb4e",
    "modules/desktop/HareSprite.qml": "a6e3fc8e7897fcd5adf40a1b0878b9a9efc5edbb8ffa87c2f8b11e8104a82a3b",
}
PREVIOUS_VISUALS = {
    "modules/bar/TaskViewport.qml": "4a7277813a6905e2a4d971d7b8d263498e0abfda3af9b0e566d01fcc32726bf4",
    "modules/bar/DeskPanel.qml": "7af22594010205d5c41ee9de241a51c2185f21c38573f4b1461490afc1a69646",

    "tools/helper/lamp.cpp": "d7e76cb2c7795c9abedb802e88d1579b854ad90fdebe315e15f6adf4fa29d531",
    "modules/desktop/HareSprite.qml": "63f5276c7ba72261d61ef5ead149560e3724a2adf4dfcc5d48a85f148e765e12",
    "modules/desktop/DesktopHare.qml": "61eff5a7d0f542c2d0ed9ac2c67a74b70d0843f53cb33cbfe4b3839b2edd01ff",
    "config/Config.qml": "09a92c7f42e932bd3fff177c91522bb81f0b648e3e16a71548739131074443e8",
    "services/Settings.qml": "05e667323ed26bd1384ed92f050f295324456bf02c80fdaad40a178ff8558028",
    "modules/bar/TaskStrip.qml": "6e754fd9b9fccc2b3ea5eca91fa9c50380eb3db4fee4e5b475ea8c2f245ee0f8",
    "modules/settings/settingsPages.js": "97b90e6fa8330b7a5b9141c53cc2d0dc9a2b4aa106c6e08f617288adf8e132c2",
    "integrations/fastfetch/config.jsonc": "45b7198a2bdb242bd72dd2164e1e852f04d9e1ab954b02d4a7a4000033fa49a2",
    "integrations/fastfetch/hare.txt": "d7ec909a78c5fff5b15e5bf5e6c4fd2d4285eee62eab77a426f8557f8b85f6ee",
}
PREVIOUS_FREE_RESIZE = {
    "scripts/session.sh": "cb4e7ee87e2fd9b0aaa7ec51de9444fa7c1d3209729f47ebcc9931b40a58d5cd",
    "tools/fs/zaiacfs.cpp": "d304004afa192a7e7ccff0b62efd71406e1e6c3f24c8fe6de01c2164f965a902",
    "modules/desktop/WorkspaceTerminal.qml": "effdea1b06879b0928a73e984fc359e5d135b7dddcc60669f1ea39a73ead0be6",
    "services/WorkspaceTerms.qml": "42d5087ce02c670a8c23d4a10d7639b410bd6a3f3461ba82e18ec33cb4bc2c82",
    "modules/desktop/HareSprite.qml": "6f7b965ddd3da84c54779eb3415bd260b00e53cbd63de0596cfc5277d44a42a9",
    "modules/desktop/DesktopHare.qml": "1f574852352d39eda6bb9aa58d854c83b6141202355433b78c5c44781b1576dd",
    "scripts/terminal-bin/lavalamp": "875be16df7adf26a93b84578e0521dc0a8d492aa74b17636e46700954032483a",
    "scripts/zaiac.fish": "1a401244f326109889e471a160a17fe46f56eccab6520b583312844014757b80",
    "integrations/fish/completions/zaiac.fish": "e6e554880fa41937f6f7d458f6438e89770fa3fec0654770e9e3f17d08d0fdf5",
    "services/ZaiacFs.qml": "ad72bbf7378d084fd3adb47a7fbbbc3e1f131ab140b4a3ba4fe3a2771fba3b2c",
    "scripts/clip-keeper.sh": "e8bf352931449f6a04ebe209bf910641a33f29ef12d7b25579b3f11d300cd67a",
    "scripts/clipboard.sh": "47a79106b67687c5d04d408c8aedde4fb5a05a8aeed9d3512c7fb84dababaf99",
    "services/Clipboard.qml": "8aa9eaf83070a73c4590f872ca3225c75815f030bb82f827a0a16ddddd79ab1b",
}
PREVIOUS_DESKTOP_PTY = {
    "modules/desktop/WorkspacePty.qml": "dc1d95c366fb1169f96a43e81d20c7c4aa1344ed476e5c8c3c9cdc4bb5eaee7d",
    "modules/desktop/WorkspaceTerminal.qml": "9b9b8e80911da37e4d9ab1ff4f96c025c3878d30ba1efd3f58e5865437d3e6d4",
    "services/WorkspaceTerms.qml": "0a816860052ad4e0ea587c4233e356bb568626c9f5ea5b00829ba1bc076e8ba7",
    "integrations/fish/conf.d/zaiac.fish": "40d490c3822ccf8a238e7cb9a07c3641fd964df7d487d1196feddea4d412826d",
}
PREVIOUS_WINDOW_PIN = {
    "services/Settings.qml": "52cccf1cb9f26eaf38950a5f1e4f4e07f29aac68d0743fbdc5ee2928899793ec",
    "config/Config.qml": "8cd2cc600dbf05b62d950da38e47d1168fd3421bd51dc3a81b820fede21f927b",
    "scripts/start-session.sh": "911fa21a8108af3ca1e9a8730a43964344ab828dda477b2e68639758d736e841",
    "integrations/wayfire/revish-deco/revish-deco.cpp": "edf2644ee09fa930e526132f3514a4b6ae29a9fa9b4d55a19b08144f579c0b51",
    "modules/desktop/WorkspacePty.qml": "610ed4a0fdfc73229ec88fd8c122d06087cd3759ad9904ef3f191a8ec0819963",
    "modules/desktop/WorkspaceTerminal.qml": "7930e54a44a9fe51ae1ce22ad074f4f0f65c8299965f3b8ed26b63a2148d66b3",
    "services/WorkspaceTerms.qml": "7794c78b3256c9d6ad55cf660d039bd812543117601fced79e8b798473569464",
    "modules/settings/DesktopMenuEditor.qml": "f841ff173c0f8247ee8616000ba2b112aa654206ae93e4bdd51da084c451a261",
    "modules/desktop/DesktopHare.qml": "4391f28fc35928ae10aca785bd48b834dbc5a4bcbbb06f9a3c0abee5e130c116",
    "modules/desktop/DesktopIcons.qml": "790b7bcba28a29cd171169c9acccab5cd3154954a9aa52f2a49f5367505b2d5b",
    "services/Menus.qml": "4f313649f4590d8c32df2b206e09646da4e9308d5e340cc6497ccc7c03fffe45",
    "modules/bar/TaskStrip.qml": "f8e7501198215feb50af68f4a3e80ed9e7339fde3fa11dea378e9eebf6fac4f5",
    "modules/dock/Dock.qml": "7d35837cbc39f2af09f9b61cb00b2e828bbb0425ac34bdf8b5478a258c84b9fd",
    "shell.qml": "9e63253004f6d8abcd6f9aa39e3cde2b4517e4664d94a7f1865f4833bf58788c",
}
TOOLKITS = list(PREVIOUS_TOOLKITS)
CALENDAR = "scripts/calendar-sync.sh config/Config.qml services/Agenda.qml modules/settings/CalendarFeeds.qml modules/settings/SettingRow.qml modules/bar/CalendarPopup.qml".split()
DESKTOP_UPDATE = """tools/imaging/imaging.cpp components/SceneDetails.qml components/GhostScan.qml integrations/fastfetch/hare.txt integrations/fastfetch/config.jsonc tools/fs/zoriafs.cpp tools/helper/wf.cpp scripts/logout.sh scripts/zoria.fish integrations/fish/completions/zoria.fish tools/fs/ninep.hpp tools/fs/wires.hpp services/ZoriaFs.qml
config/Config.qml services/Settings.qml modules/settings/settingsPages.js services/SysMon.qml
modules/bar/Bar.qml modules/sidebar/QuickTile.qml components/AvatarDisc.qml modules/help/AvatarCrop.qml scripts/avatar.sh
modules/desktop/DesktopIcons.qml modules/desktop/hare.js modules/desktop/HareSprite.qml modules/desktop/DesktopHare.qml
components/ClipThumbnail.qml modules/launcher/LookingGlassLauncher.qml modules/launcher/CommandCenter.qml modules/launcher/Launcher.qml services/WorkspaceTerms.qml services/Menus.qml shell.qml""".split()
EDITOR_PANELS = ["modules/panels/NotesPanel.qml", "modules/panels/StrataPanel.qml", "preview.qml"]
DESKTOP_UPDATE = list(dict.fromkeys(list(COMPAT_QML) + PRESET_MEMORY + RABBIT_FILES + SIPHON_FILES + MIN_FILES + EDITOR_PANELS + list(PREVIOUS_SFX) + list(PREVIOUS_DIALOGS) + list(PREVIOUS_PLUGINS) + TOOLKITS + CALENDAR + CLIP_FILES + DESKTOP_TERMINAL + LOGIN_FILES + DESKTOP_UPDATE))
DESKTOP_MENU = list(dict.fromkeys(PRESET_MEMORY + RABBIT_FILES + SIPHON_FILES + DESKTOP_TERMINAL + DESKTOP_MENU))
PREVIOUS_RIO_LAUNCHER = {
    "modules/bar/Bar.qml": "9b6a6a95c5ec051dabe021020b3344311a173924068eeb641decb676bd5e9577",
    "scripts/logout.sh": "a64fb45b10fa3a6058b8d7766b06f6d8dad9671c4e86933fe00269ba393df185",
    "services/WorkspaceTerms.qml": "1c6f58b5113bf78c6fd01f4c311f2ac5fd89771a558a97f9c96bb015e425883a",
}
PREVIOUS_EXTERNAL_TERM = {
    "services/SysMon.qml": "b8cd03f28fb394877228199ee259deab56719c8e00bc3e4713175cb32312dc2a",
    "modules/bar/Bar.qml": "c71f62cbcf6223130d4ffc5277721dfd204b80c008a7764be3b652db1e2909b5",
    "scripts/start-session.sh": "146ba6aa0bd8fe8092f5e1e66f8dc36f148c3e22b0a53c2af80e7949fb3e46be",
    "integrations/wayfire/revish-deco/revish-deco.cpp": "2885a6d012e45c8afca7e516c214b386e862fb9371d0554832cec07f4a7432ad",
    "services/WorkspaceTerms.qml": "59813a0dd9ae7db2355acb0f08eaaf297346e0b0846f7c124df72ad6f06887b7",
    "services/Menus.qml": "d9029c298a83f39df2d10acca7d0e285d7c73a29fc1665259a8d9ad8897d3168",
    "modules/bar/TaskStrip.qml": "6e754fd9b9fccc2b3ea5eca91fa9c50380eb3db4fee4e5b475ea8c2f245ee0f8",
    "modules/dock/Dock.qml": "bc22d7711ecab3d8b5dafc67deb514db42f22f41420fa80981e1d755f3efc359",
    "shell.qml": "ffed6d6c244b10788ae38f281fb877bc9ee87868c870597f2b6f7def45ce061c",
}
PREVIOUS_RIO = {
    "scripts/zaiac.fish": "8ab8139f773b8d9a19e10b1b51b503b6b228d91f60cab677eb19c691800fa393",
    "integrations/fish/completions/zaiac.fish": "06968a0188d8f8bcbfd18e4e495ffad815487b84a5790f7479cc45aedfeb5ffd",
    "tools/fs/ninep.hpp": "72acd404fd8adf017b77851b179063e9750ee4854033393f9f4212a90cb51144",
    "services/ZaiacFs.qml": "accb61206b4ff947386dd7d590f50572d51f699cd668b541c140ce8829831058",
    "config/Config.qml": "7a35cd9b80edacd82b5a27151172dd11c3e63e61bbf99901f33d4a829c53d56a",
    "services/Settings.qml": "ca8f0ad4c87b217a13c6905317a4d3445b241720e7b95e4dc3cc8a834dd28f4d",
    "modules/settings/settingsPages.js": "4fc90eec5ac73b18f76006c4935cc53e55144ba3634ebea3a9896d97a02be29b",
    "services/SysMon.qml": "da369a3eda23cc36baa8a288ea1aeec7eb6f3332d0431a38ae8b8e0e3f9d3066",
    "modules/bar/Bar.qml": "2f5338334a832474dd1b4449451645ad2497de35d1598de491e05f534f7fec12",
    "modules/sidebar/QuickTile.qml": "c09955de5da8306a011cb92012fdd6fbbebad911ee0385d3869f0f64ab815208",
    "scripts/avatar.sh": "1630312a5d2a9a891783dedcaeb7b80135e2187afc6edf3f786ab2f20d46304f",
    "modules/desktop/DesktopIcons.qml": "f064311111c0c035071ee9d7314725df5684918236939717b6e85307f8fcf0c4",
    "modules/desktop/HareSprite.qml": "6b2dde816e5de8ed982e0c5c2a46b5b46fd3816b6a6801e165af33262386532e",
    "modules/desktop/DesktopHare.qml": "5e6e6d9235c37882b8e212f8a7b2ba01bee74c5dc2d8c0313b2b54d83a0044d9",
    "modules/launcher/Launcher.qml": "f9d84a77bf46d71317f57eea998fd002a9235fda1a36793243cceaa15402d6c5",
    "services/WorkspaceTerms.qml": "46569f0bced9a640e5d7331d456fee363cabae240fab1cc51e8ea287ce57576d",
    "services/Menus.qml": "d7eea95b71dbaf4ed8c087ac366faecc8f8117437398adaf8139d81997f8710b",
    "shell.qml": "68e8597574d76fbd3b9d33bc6a5d43f254bb8b0a530d059c88cea5d8a9b3c1cf",
}
PREVIOUS_FISH = {
    "scripts/zaiac.fish": "94087624b83327ae68842f48044295ae96be72cb5e1835799845b72fd8b90252",
    "integrations/fish/conf.d/zoria.fish": "68a884f4934cf9d2295784e0b1717194cf9d2058a17acea70c5bdedec8974794",          # 2f4b5ab, before the fetch works with a config of your own
    "integrations/fish/completions/zaiac.fish": "fee38bb3119650328b4cf13b312b925281075942c85b767f7badfb35358c5aa6",
}
PREVIOUS_9P = {
    "shell.qml": "9350cefb7976e54fcc19cfad643860308902c3f6c7fe7b86d6d5912144398704",
    "scripts/zaiac.fish": "26bdb0f99da16dec31cc1b1ed0a66375d3b9f1745ead1f330ab49e6e5a8cf805",
    "integrations/fish/completions/zaiac.fish": "765de5534571ac45f27b5f49b77229a2ced7c56f2095f9910e0e4be1b13097cb",
    "tools/fs/zaiacfs.cpp": "0296d147b1db0c27767f3301fdee1b14d35d6bcbfb83fe3cf5c92b8015b3fc84",
    "tools/fs/ninep.hpp": "2779aa02bbb40e8a286df9114c2b02699e7b986e15d0ab45f1ac2de657b8f1dc",
    "services/ZaiacFs.qml": "509c2f6758a88d88857767e99079b83cc5984425d2a64c8020facba763927b1b",
    "modules/settings/settingsPages.js": "4979a19d686d3654014447bc8873455d2e76c23f7e63f7bb120194328e8d3e0c",
}
PREVIOUS_DESKTOP = {
    "shell.qml": "3436475961252eabe619027b76214a4dc8f0471abae66cf4c3b6b43e8b358e01",
    "services/Menus.qml": "bd5893fc764b3278a613260bdfc2ac3eeea1a08f9c21d3ccd615d2501ac24dc8",
    "config/Config.qml": "dfd2cd5575061767b71f1fe999afee37ec12a8fb8e5e131cc8a45d4399236d75",
    "services/Settings.qml": "e7c644af66b028073b2ca3bdcab2f0645ec9261c3bed701ea696858bb64ad8e6",
    "modules/panels/SettingsPanel.qml": "e2b3b50c5636c9495122e0956a68c882574e943c5dadf9e7d1f38385646f7d13",
    "modules/settings/settingsPages.js": "a3d58a1f5e53089332bc2994b54986a02772583f0e6578c242eb7fe44cb69d93",
    "modules/desktop/DesktopIcons.qml": "bec868b5fce24e31315e5532609bc6c6c65d1d25a6a5bd9b67b31238ae773eed",
    "modules/desktop/DesktopHare.qml": "9b75deb71d506a602a9fc8f527b311f19eb62c580b6f2c89a747f870c10f29d3",
}
FILES = FS_FILES + SONAR + """tools/helper/wf.cpp scripts/install-sddm.sh tools/helper/adapters/login.cpp tools/helper/tui.cpp install.sh tools/helper/system.cpp tools/helper/install.cpp tools/helper/adapters/keys.hpp tools/helper/adapters/keys.cpp tools/helper/settings.cpp
tools/helper/adapters/hyprland.cpp tools/helper/adapters/wayfire.cpp assets/frames.json
presets/attache.json presets/bento.json presets/memo.json presets/looking-glass.json
presets/tea-party.json presets/red-court.json modules/bar/TaskViewport.qml
services/SysMon.qml modules/bar/Clock.qml modules/bar/MediaTicker.qml modules/bar/TaskStrip.qml modules/bar/Bar.qml
config/Config.qml services/settingsFile.js services/Icons.qml services/Settings.qml
modules/settings/LoginTheme.qml modules/panels/SettingsPanel.qml modules/settings/FontSamples.qml modules/settings/SettingSlider.qml modules/settings/SettingSwitch.qml
modules/settings/SettingCombo.qml modules/settings/SettingRow.qml
modules/desktop/hare.js modules/sidebar/QuickTile.qml components/AvatarDisc.qml modules/help/AvatarCrop.qml scripts/avatar.sh modules/desktop/DesktopList.qml modules/desktop/DesktopIcons.qml modules/desktop/HareSprite.qml
modules/desktop/DesktopHare.qml components/ClipThumbnail.qml modules/launcher/LookingGlassLauncher.qml modules/launcher/CommandCenter.qml modules/launcher/Launcher.qml services/HyprWindows.qml
modules/bar/DeskPanel.qml modules/dock/Dock.qml modules/desktop/snow.js
modules/desktop/SnowField.qml modules/desktop/DesktopSnow.qml
scripts/edit-picture.sh modules/notifications/NotificationCard.qml
scripts/hypr-dispatch.sh scripts/logout.sh services/Compositor.qml scripts/session-common.sh scripts/session.sh scripts/labwc-session.sh""".split() + DESKTOP_MENU
# CART's viewer and music, the fetch logos, the bar islands and the preset REDLINE: dependencies before their users.
LATE_FILES = """services/FetchLogo.qml components/Box.qml components/PopupPlacement.qml services/Ui.qml modules/bar/Chip.qml modules/bar/Island.qml
modules/bar/Workspaces.qml modules/bar/BarPopup.qml modules/bar/MediaPopup.qml modules/bar/UserPanel.qml modules/notifications/Popups.qml
modules/cart/CartHint.qml modules/cart/CartKeyboard.qml modules/cart/CartSide.qml modules/cart/thumbs.py modules/cart/mpris.py modules/cart/pad.py modules/cart/steam.py services/Media.qml integrations/udev/70-zoria-pad-wake.rules
services/Admin.qml services/admin/CatOverview.qml modules/settings/AeroControlPanel.qml services/Panels.qml modules/panels/SonarGuard.qml
integrations/applications/dragnet.desktop integrations/applications/shellac.desktop presets/brass.json presets/halcyon.json tools/apps/dragnet.cpp
modules/cart/files.py modules/cart/CartViewer.qml modules/cart/CartTile.qml services/Cart.qml modules/cart/CartScreen.qml
services/DeskWidgets.qml services/HostedMirror.qml modules/desktop/DesktopEditor.qml scripts/locket.sh assets/locks.json
assets/wallpapers/redline-rooftop.png assets/wallpapers/redline-rooftop-quiet.png presets/redline.json presets/index.json
README.md ROADMAP.md PRESETS.md assets/wallpapers/README.md""".split() + sorted(
    str(p.relative_to(ROOT)) for p in (ROOT / "integrations/fastfetch/logos").glob("*") if p.is_file())
FILES = list(dict.fromkeys(LATE_FILES + list(COMPAT_QML) + PRESET_MEMORY + RABBIT_FILES + SIPHON_FILES + MIN_FILES + EDITOR_PANELS + list(PREVIOUS_SFX) + list(PREVIOUS_DIALOGS) + list(PREVIOUS_PLUGINS) + TOOLKITS + CALENDAR + FILES + ["tools/imaging/imaging.cpp", "components/SceneDetails.qml", "components/GhostScan.qml", "integrations/fastfetch/hare.txt", "integrations/fastfetch/config.jsonc"]))


def read(*args):
    return subprocess.check_output(args, text=True, timeout=10).rstrip()


def running_checkout():
    """Only consider a ZORIA shell on this display, never another Quickshell app."""
    display = os.environ.get("WAYLAND_DISPLAY", "")
    candidates = set()
    for block in read("qs", "list", "--all").split("Instance "):
        fields = {}
        for line in block.splitlines():
            key, sep, value = line.strip().partition(": ")
            if sep:
                fields[key] = value
        shell = Path(fields.get("Config path", ""))
        if shell.name != "shell.qml" or not shell.is_absolute():
            continue
        if display and fields.get("Display connection") != "wayland/" + display:
            continue
        path = shell.resolve().parent
        if (path / "scripts/session-common.sh").is_file() and (path / "presets/index.json").is_file():
            candidates.add(path)
    if len(candidates) != 1:
        raise SystemExit(f"Found {len(candidates)} running ZORIA checkouts. Specify the destination explicitly.")
    return candidates.pop()


PREVIOUS_PANEL = {
    "scripts/build-apps.sh": "6e51db73c7801d0497cea41b438c8e90657468b82bb907bd765af3473dc32ae1",
    "services/Settings.qml": "0a18fb9cd643ad375c4557237f017fa89d577b2241886086780f00fb18b60ef5",
    "modules/bar/TaskViewport.qml": "6e328a0f8176f2f4f955780381a7ce03d91f577318fb3017770dd758677f2d1b",
    "modules/bar/TaskStrip.qml": "16737668fa59a5251f038cb4540ccf8cd6cfbea5d24b02cf8635d0010684ac1b",
    "modules/bar/Bar.qml": "56b87856c62ed316f854af60cb5878f458133da0868d9876303cb855cdb98df2",
    "modules/bar/Tray.qml": "afe56cc8d88fdfa62bb3a5f7d0ccd885ca35a623666491231721ebc818d3db68",
    "modules/launcher/Launcher.qml": "eec2e5e3b0fe9f97c7df6a0f4364792900784ee302ed49293e976473bae2f303",
    "tools/apps/files.cpp": "902f59f6497918f1451401a54d0c42653056b3f297cf7690b6127e67450aa076",
    "modules/settings/settingsPages.js": "269302058e4c041d1e89be9e42ee1882e71e46008a1bb8314530bfdcb21fa8e8",
}


PREVIOUS_EDITOR = {
    "modules/desktop/DesktopIcons.qml": ["f53d893ce0acd5ec28a818d43620481d1750d58a152a46091ea5bb56fef4e767"],
    "shell.qml": ["2f3ce4a0d924c47fe324b49d421431d974a98eda06610e2b0ea8dbe21e9e41dd"],
    "tools/apps/files.cpp": ["dbcfcb156d80fcf16581b7bf48065df0edacb3961078840abb69fe3a390ffa5a", "981b432ba74e39c9f572199c7410bd9c2c64a3597d5b2295b70273820c2e221c"],
    "tools/apps/weles_ai.hpp": ["dfa5295ff51886be044cdf1164ee790ebda6f3b43a3ed50fa9d5f47910b588cb"],
    "tools/apps/weles_editor.hpp": ["bc8f6c47864f3b581ee7611438d8bbd2ea0d6ebe2bcde27df7b0f5cda28be39c", "4bba2553b6433c8de0bf12dbad9de46d283b136d1436716d216bd417073547e2"],
    "tools/apps/weles_tui.hpp": ["b12f8268df11bb14fd7e57896110aafcf388a702a21858f21eaad5cd00bc28f2"],
    "tools/apps/weles_lsp.hpp": ["3a823049220381321fb857fd71cb2dcfebdd1de003fa6e9674ace28c5ce7c30b", ],
    "integrations/fish/conf.d/zaiac.fish": ["1e63a37d19d29605e0992d6a0f78aad7d54ace7db8b2ead84348b826ff7e5937", "2dc089ca2808c4d0c8bfe018e2c4527919180e8ffb323d1d35308aa6404e1576"],
    "assets/app-icons/revish-weles-32.png": ["88b8bd7ae75875cc18650cbaef54ae718a02a97b86b98f1404a743dab1cb2c87", "225b721ea5635387f7f53646d4dfa179b8aceb30afbfb16689b09c0cd04da563", "35803457ea5cf8697b3085ee48c113939d8ccb588af544d3a6b5a3ae10a019c9", "4121882acbc8558011fb55955b7519cf7e57a91f10de0f2401842f87fd2a3868", ],
    "assets/app-icons/revish-weles.svg": ["6f19ea7467d891a23ff8735faea6cff35a67f2f00c84e5a4acca94562245f56c", "ecbe36121191f65d4060ddbbb16f9d4ece156d507ff3f763537bf5d109110ff3", "a5a4a05f72238cb5d9f51ad74978af89c044cc53629fb0b77053d9ede80f8960", "89e651f623d85ae2053cadde59c17abeced6112a5c7bf5a49886d727dabc0f17", ],
    "tools/apps/nox_sandbox.hpp": ["9263e16e24eca84f3bd5d60eef886be2a3b629df9d3f9366736844de5f96483b", ],
    "tools/apps/nox_tools.hpp": ["dfd1336b4dbd0871dbe1206235ba666245cb2d42c4041c1fdb5d6f3b6bbce431", ],
    "tools/apps/nox.cpp": ["75917aa477cb7a561f3e66c253a91163ca70ef5026ed8baec165544e131d743c", ],
    "tools/apps/weles_settings.hpp": ["93896ed61860091e21822db57a4ed9717aa74507c797cda8d9224657cb9f051a", ],
    "tools/apps/weles.cpp": ["17b27d0248c3cafa49ca2ba06b656e640e89ab23b9dc3de2b65118e73ff32455", "b6f231dc995b38932cda4a298d377bd8ad7cc9722cb44401c02118b1e90a43fe", "2528db9f93882690657fd6af294c80077e205e80e4850b3c91774ec4da3b7916", "339ea4c762580a8eb547f2c9c1eea9a84f1f3086ad948b731a4319472e54dc2a", "a72ccbfbc574a5e7d72c97f63714417f20518f4e64cea5ef403aaed68abfd7f6", "a3a777b4e94b09ef7d3be1919fe3ae95f382189d0911db0d4c2a54aabf47b199", ],
    "integrations/applications/revish-weles.desktop": ["5df8e34b2cac8534a722a98b199f0cbad3c6090da792b6eb93ee238ac6253b13", ],
    "tools/apps/weles_tapp.hpp": ["49ed2168d67850f76d8e55deed7bc3bc73aef31a2319c6995426ac4ee95c193d", ],
    "tools/helper/install.cpp": ["df0dff09b872a1cdf26381b6612877f010b888601c16a6dc14958dd8966b7f2e", "3af8e59cf34d1233eef8a33a0d9bb58bd0c1b78ec414e1db446239d771e0b7b6", ],
    "tools/apps/min_terminal.hpp": ["e3dc6a51a1fdae10deaaeaeaf203f613107419670585d2f3263593529c0a23ef", ],
    "tools/apps/min_tui.hpp": ["25c19d7149df6d8fb7b045a3fa3b8a35707c405e4e1c64c55b525ecd950725bf", "b6e18c929f764f1f5995faa26d8001e5f7e4e6c9e69d36afb62029e97aad5397", ],
    "tools/apps/min_prompt.hpp": ["7bddb8dbec2a6d53b5e118a63c379a927bcba24c8ce41aa8fffe9902b31c7740", ],
    "tools/apps/min_ai.hpp": ["8cbf2a6d92439b17e3a0e12ac728706d892930acdafff12de4a2064d9cb7b4f9", "7711501274cfb732336a97eb24f259ae187d89e8a33a59c2de50961cb9a1b68a", "d2b66d36d033c1b3ed9adc42e2c29f7955a64dc60fa4211075f8bc7bab834b67", ],
    "modules/launcher/LookingGlassLauncher.qml": ["465a8cf272a86a3c29406f1b7dbd5248efb425e3eda9c72cb49b9b06b253da78", ],
    "presets/looking-glass.json": ["af465384ce79ee38061bf629c00f28236cc36da1333919aeddeb4b35a086ef47", ],
    "services/ZaiacFs.qml": ["537f391b88fad4049f299abb52bca0e08b3c44bc7c271669cea7f28bdeb11c7a", "cf6f38f8720012955b81158ff7527b8a12fcefdea169ef5b77e2adadd04f9686", ],
    "tools/fs/ninep.hpp": ["52de5fe02b3e6b1e01077bb03be2e666d4a1a40c27afd619960aed6401a0b55a", ],
    "tools/fs/wires.hpp": ["77f6008f18eec807c774f443eeb83d27d762fef833b8d843949fa9a41722c5c6", ],
    "tools/fs/zaiacfs.cpp": ["26297efa337c8fb5aa3c48e7c04d50a42e256c574b81241ef8d9680ed99c4742", ],
    "tools/apps/min_welcome.hpp": ["a7b7b4d55c7ceb1d982973e074715553629542cb04b4aa66489b1b51fcdb8c83", "7a8128240c40468195de81e37bbe289264bbf075d8105e80323a11d055f24bb6", "4335e9616665fc3fcc15e1f507ab037298af7f37d9e88c9311af377184880b9e", ],
    "modules/launcher/EverythingMenu.qml": ["94c6f0c625d9570d7541bb69e07546e3c6e275c208053baa99ced34e2c44909f", ],
    "scripts/build-apps.sh": ["d874d6e9ab8277ee70b1b9213598834b2c0979515eef8abb80396b83e68c4660", "a7de9c9f22da87308a78d6003b4ba1bfd6f1e589d9ee7490561a56609e5e11fb", "c6ca4080a6f4c9d07dc598aa64a5465f32fb19a141a34af8f449b01f13407536"],
    "modules/desktop/DesktopHare.qml": ["131e44fc0eb94bd6965f4971786f9bee5503a6241fecaaec4475f32c9ba5b527"],
    "modules/desktop/HareSprite.qml": ["ddd18d86ae7e8f3a63f429939b2223b184835eaddeb68b84263bf6eebffb0295"],
    "services/Settings.qml": ["32543bd32b240a4b82d7998bbe36830dbb9288a38143c849fa42c234d72258ca"],
    "modules/settings/ChangesPage.qml": ["1d79d8495eb717814d2880d7ce7898735f65c419e850145ec1af769accaad693"],
    "scripts/zaiac.fish": ["950e02ff96bb26f88f60b036c6e7816efa1897a31c8d6e1fb07899818686ac53", "55aec6e34035f07fd88ccc9b7605a51bf9ee78a28fae5373825838b0c14c5eec", "07f8dcfff6a9eeb02e3bb237e5e83996c9cf7805763b100a2dc68018ea24dca7"],
    "integrations/fish/completions/zaiac.fish": ["910d87da06bf52e4ac6d030d31c84b9cb368adb20dcf9d2dbd6d64bbe32c757f", "2ee035fbb197a6c05a7a89f27003464b61431a289182c8acc35e6257812fab86", "26ec4a325b7188fd1239584f4e52fcd945e746d1c42456f10c3a5f013ca33354", "9439894813b9a63333b068faeb516e240a5b7ff3f7053f4d691313fbdb6afeff", "d6bbeffc06a2f4550cfc55d20be0d4d16e3d9777ce42336e3896f3f30d613b66", "bab86711c90a7c944adf630e85cc71fc73bee6a8cab5e3fe8dbcf907ef17c79e"],
    "tools/apps/min.cpp": ["8778607b5dc52f07fecc0b92fc1eaffca0827b3449afa614ab5eb041647f7bcf", "a823b858da41860e87b7d02a2c95a9fc33b7aac75c74f7bdf265b9ab913b1285", "d227f07c0349567a8d5bb7841f6620dca6fe303fee8e53f19fde3cc809723677", "3ed227595fec7be95e39b4d8f2e3d9ebd8408ea929bc04619e1f7ae221025641", "cf02841cf0b7dd8b7d0474a819190db52efdbf0fdb458e4086f9db2c57a99589", "be17fc5fbb3278b4c814ae17471398334261c78e73ebd7aa2e25bffa702a88eb", 'f04fb1daad6644ea2be7f2490bf9aa3b076ebb23667e236b2b908cd0dac8697e', 'ff4a8755b1437aff84522e8c9df361338c0ca288013b17668eb45af94defffb6', 'd43c8b115854979f81ece11c8cd562879e18db8c552c672984173a2f1c511714'],
    "tools/apps/min_lsp.hpp": ['eff8ead92ea405da954d1c12e0bcfc0cf08823326ba549394a4567b111f8ede2', '4a85a531e0e9716cf28371072a2ae418b53b33533fb8e445ee6ce260ff59b8a8'],
    "tools/apps/min_editor.hpp": ["085f4e49bf5e8407c66337d9e71a13433cbbfe2ff84bc16ab047e05d01e48320", '547c2ebb9dd16e7a2a6f2b53737261593ec5b7ba1bb8ff81fd8b9610cd37073f'],
    "tools/apps/min_palette.hpp": ["ce70f13bd4824a4ac42b8a0a47050ad24be3700159457c49449a595dc583513f", '8beec61370c80d2de408d358e4ece652d4addd86a9d10e5a2b42eefffa811f60'],
    "modules/launcher/Launcher.qml": ["e341a3624658bf637a5933f697d6767f10c9d41ae979d8bd67c21d1f9f404f32", '0586dc18735c21d7ad05ee321715488730bc0e9a572762f145776e65f4ed9c1c'],
    "modules/settings/settingsPages.js": ['3f8d9e4d71013784e42690d5e2eeaa0a132eec3545090f60b646de14f41f22ac'],
    "services/Downloads.qml": ["e35b9c73697c737ce00254f62fe1a190bddc4a34f8ccd3d7000949fe1e06b474", "8404556def5063934dfc556e11a57c672fab7e339dbb8caa534251c1af967243", '9e85f1c65f1817682c4c8fd4ad64013f00ea5f76fe46d93654bb64df3be595fb'],
    "modules/panels/DownloadsPanel.qml": ["b3284957960d991f3d98b7e18a7d6ba8671dfb059fb4686a5c37ecb5e6ef2687", "799b1c9e66bf1e7627483edc78ceb1530744cae7e45a9fbce259bc88898452f3", "c2ae9d49b5ed74f00837238ae6d07e37d064fc57c463e3303a54e2249fd7615d", 'b37ee16829af5e9cb691d250d00de6a847591945b7ee51c5235abac84f21c9da'],
}


# ZORIA was ZAIAC until 2026-12-16. The tables above keep the old paths, as those releases had them; the lists of
# files to copy use the new ones, and a file's history is looked up under both.
ZORIA_RENAMES = {
    "scripts/zaiac.fish": "scripts/zoria.fish",
    "integrations/fish/conf.d/zaiac.fish": "integrations/fish/conf.d/zoria.fish",
    "integrations/fish/completions/zaiac.fish": "integrations/fish/completions/zoria.fish",
    "tools/fs/zaiacfs.cpp": "tools/fs/zoriafs.cpp",
    "services/ZaiacFs.qml": "services/ZoriaFs.qml",
    "assets/app-icons/zaiac-glass.png": "assets/app-icons/zoria-glass.png",
}
FORMER_NAMES = {new: old for old, new in ZORIA_RENAMES.items()}


def renamed(names):
    return list(dict.fromkeys(ZORIA_RENAMES.get(n, n) for n in names))


FILES, DESKTOP_UPDATE, DESKTOP_MENU, TOOLKITS = renamed(FILES), renamed(DESKTOP_UPDATE), renamed(DESKTOP_MENU), renamed(TOOLKITS)
MIN_FILES, FS_FILES, NOX_FILES, EDITOR_SOURCES = renamed(MIN_FILES), renamed(FS_FILES), renamed(NOX_FILES), renamed(EDITOR_SOURCES)


def previous_release(name, data):
    if name in FORMER_NAMES and released(FORMER_NAMES[name], data):
        return True
    return released(name, data)


def released(name, data):
    if hashlib.sha256(data).hexdigest() in PREVIOUS_EDITOR.get(name, ()):
        return True
    if name in PREVIOUS_PANEL and hashlib.sha256(data).hexdigest() == PREVIOUS_PANEL[name]:
        return True
    if name in COMPAT_QML:
        # The previous release removed these files from the live checkout.
        return not data or hashlib.sha256(data).hexdigest() == COMPAT_QML[name]
    return hashlib.sha256(data).hexdigest() in (PREVIOUS_FISH.get(name), PREVIOUS_9P.get(name), PREVIOUS_DESKTOP.get(name), PREVIOUS_RIO.get(name), PREVIOUS_EXTERNAL_TERM.get(name), PREVIOUS_RIO_LAUNCHER.get(name), PREVIOUS_WINDOW_PIN.get(name), PREVIOUS_DESKTOP_PTY.get(name), PREVIOUS_FREE_RESIZE.get(name), PREVIOUS_VISUALS.get(name), PREVIOUS_PIXEL_ART.get(name), PREVIOUS_HARE.get(name), PREVIOUS_LAMP_FLAGS.get(name), PREVIOUS_RABBIT_CARD.get(name), PREVIOUS_SCENES.get(name), PREVIOUS_LOCK_ART.get(name), PREVIOUS_CLIP_IMAGES.get(name), PREVIOUS_FEEDS.get(name), PREVIOUS_TOOLKITS.get(name), PREVIOUS_PLUGINS.get(name), PREVIOUS_DIALOGS.get(name), PREVIOUS_FONTS.get(name), PREVIOUS_SFX.get(name), PREVIOUS_WIRES.get(name), PREVIOUS_SESSION_RULES.get(name), PREVIOUS_RULE_CONTROLS.get(name), PREVIOUS_IDLE.get(name), PREVIOUS_ACME.get(name), PREVIOUS_KATE_ACME.get(name), PREVIOUS_MIN.get(name), PREVIOUS_MIN_DIRECT.get(name))


def plan(dest, files=FILES):
    if not (dest / "shell.qml").is_file() or dest == ROOT:
        raise SystemExit("Expected a second ZORIA checkout with shell.qml")
    if read("git", "-C", dest, "rev-parse", "HEAD") != read("git", "-C", ROOT, "rev-parse", "HEAD"):
        raise SystemExit("The checkouts have different base commits")
    status = read("git", "-C", dest, "status", "--porcelain", "--no-renames", "--untracked-files=all", "-z", "--", *files)
    dirty = {line[3:] for line in status.split("\0") if line}
    changes = []
    for name in files:
        target = dest / name
        if target.is_symlink() or not target.resolve().is_relative_to(dest):
            raise SystemExit(f"Unexpected link at {target}")
        data = target.read_bytes() if target.exists() else b""
        if target.exists() and data == (ROOT / name).read_bytes():
            continue
        if name in dirty and not previous_release(name, data) and not was_synced(dest, name, data):
            raise SystemExit(f"Local changes at {target}, stopping before copying")
        changes.append(name)
    return changes


def fish_copies(config):
    """Refresh only existing, unmodified installer copies, never user links."""
    result = {}
    profiles = config / "revish/profiles"
    for name in FISH[1:]:
        source = ROOT / name
        for base in (config, profiles / "native", profiles / "labwc"):
            target = base / name.removeprefix("integrations/")
            if not target.is_file() or target.is_symlink() or not target.resolve().is_relative_to(config.resolve()):
                continue
            data = target.read_bytes()
            if data == source.read_bytes():
                continue
            try:
                original = subprocess.check_output(["git", "-C", ROOT, "show", "HEAD:" + name])
            except subprocess.CalledProcessError:   # a file renamed since the last commit
                original = None
            if data != original and not previous_release(name, data):
                raise SystemExit(f"Local changes at {target}, stopping before copying")
            result[target.resolve()] = source
    return result


def sync_zoria_rename(dest, config):
    """ZAIAC became ZORIA (2026-12-16). Installed fish copies of ours move to their new names, the CLI links lead to
    scripts/zoria.fish (zaiac stays as a second name), and the live checkout's old sources go once the new are there."""
    marks = {"conf.d": b"# conf.d/zaiac.fish", "completions": b"# completions/zaiac.fish"}
    profiles = config / "revish/profiles"
    for base in (config, profiles / "native", profiles / "labwc"):
        for kind, mark in marks.items():
            old, new = base / "fish" / kind / "zaiac.fish", base / "fish" / kind / "zoria.fish"
            if old.is_file() and not old.is_symlink() and old.read_bytes().startswith(mark):
                if not new.exists():
                    copy(ROOT / f"integrations/fish/{kind}/zoria.fish", new)
                old.unlink()
    cli = dest / "scripts/zoria.fish"
    if cli.is_file():
        for name in ("zoria", "zaiac"):
            link = Path.home() / ".local/bin" / name
            if link.is_symlink() and link.readlink() in (dest / "scripts/zaiac.fish", cli):
                link.unlink()
            if not link.exists() and not link.is_symlink():
                link.parent.mkdir(parents=True, exist_ok=True)
                link.symlink_to(cli)
    for old, new in ZORIA_RENAMES.items():
        target = dest / old
        if (dest / new).is_file() and target.is_file() and not target.is_symlink() and target.resolve() == target:
            data = target.read_bytes()
            try:
                committed = subprocess.check_output(["git", "-C", ROOT, "show", "HEAD:" + old], stderr=subprocess.DEVNULL)
            except subprocess.CalledProcessError:
                committed = None
            if data == committed or released(old, data):
                target.unlink()


# What this script wrote into the running checkout, by path and content (in its .git, so never committed): a file it
# put there, changed later in this checkout before a commit, is its own copy, not your edit, and may be replaced.
def synced_record(dest):
    return Path(dest) / ".git" / "zoria-synced.json"


def load_synced(dest):
    try:
        return json.loads(synced_record(dest).read_text())
    except (OSError, ValueError):
        return {}


def was_synced(dest, name, data):
    return hashlib.sha256(data).hexdigest() in load_synced(dest).get(name, [])


def note_synced(target):
    target = Path(target)
    dest = next((d for d in target.parents if (d / ".git").is_dir()), None)
    if dest is None:
        return
    record = load_synced(dest)
    name = str(target.relative_to(dest))
    digest = hashlib.sha256(target.read_bytes()).hexdigest()
    record[name] = ([h for h in record.get(name, []) if h != digest] + [digest])[-8:]
    try:
        synced_record(dest).write_text(json.dumps(record, indent=0, sort_keys=True))
    except OSError:
        pass


def copy(source, target):
    with tempfile.NamedTemporaryFile(dir=target.parent, delete=False, suffix=".tmp") as f:
        tmp = Path(f.name)
    try:
        # A freshly synced source must not look newer than its own build.
        if source.suffix in (".cpp", ".hpp"):
            shutil.copy2(source, tmp)
        else:
            shutil.copy(source, tmp)
        os.replace(tmp, target)
    finally:
        tmp.unlink(missing_ok=True)
    note_synced(target)


def sync_helper(dest, files, changes):
    if not any(name.startswith("tools/helper/") for name in changes):
        return
    target = dest / "bin/revish-helper"
    if target.is_symlink() or not target.resolve().is_relative_to(dest):
        raise SystemExit(f"Unexpected link at {target}")
    subprocess.run(["sh", ROOT / "scripts/build-helper.sh", "--if-stale"], check=True)
    if changes != plan(dest, files):
        raise SystemExit("Destination changed during the build")
    target.parent.mkdir(exist_ok=True)
    copy(ROOT / "bin/revish-helper", target)


def sync_min_command(dest):
    # Weles: `weles` is its name, `min` the name it had first; both lead to the same program.
    # A min link to the old program (bin/revish-min) is moved over to Weles; any other entry is left alone.
    editor = dest / "bin/revish-weles"
    if not editor.is_file() or not os.access(editor, os.X_OK):
        raise SystemExit(f"Weles is not executable: {editor}")
    for name in ("weles", "min"):
        link = Path.home() / ".local/bin" / name
        link.parent.mkdir(parents=True, exist_ok=True)
        if name == "min" and link.is_symlink() and link.readlink() == dest / "bin/revish-min":
            link.unlink()
        try:
            link.symlink_to(editor)
        except FileExistsError:
            if not link.is_symlink() or link.resolve(strict=False) != editor.resolve():
                print(f"Keeping existing {link}. Run {editor} --tui instead.")


def sync_weles_icons(dest):
    data = Path(os.environ.get("XDG_DATA_HOME") or Path.home() / ".local/share")
    apps = data / "applications"
    theme = data / "icons/hicolor"
    gui = apps / "revish-weles.desktop"
    for entry in [gui, *apps.glob("zoria-tui-*.desktop"), *apps.glob("zaiac-tui-*.desktop")]:
        if entry.is_symlink() or not entry.is_file():
            continue
        text = entry.read_text()
        lines = text.splitlines()
        if entry == gui:
            if f"Exec=sh {dest}/scripts/app.sh weles %F" not in lines:
                continue
        elif (not {"X-Zoria-TUI=true", "X-Zaiac-TUI=true"} & set(lines) or "Name=Weles TUI" not in lines or
              not any(line.startswith("Exec=") and line.endswith(f' "-e" "{dest}/bin/revish-weles" "--tui"')
                      for line in lines)):
            continue
        if not {"Icon=accessories-text-editor", "Icon=revish-weles"}.intersection(lines):
            continue
        for size, name in (("scalable", "revish-weles.svg"), ("32x32", "revish-weles-32.png")):
            source = dest / "assets/app-icons" / name
            target = theme / size / "apps" / ("revish-weles" + source.suffix)
            if target.is_symlink():
                continue
            if not target.exists() or (target.is_file() and previous_release("assets/app-icons/" + name, target.read_bytes())):
                target.parent.mkdir(parents=True, exist_ok=True)
                copy(source, target)
                os.utime(theme, None)
        if "Icon=accessories-text-editor" in lines:
            entry.write_text(text.replace("\nIcon=accessories-text-editor", "\nIcon=revish-weles", 1))


def sync_min_entry(dest):
    # Only add a launcher beside an existing INDEX entry for this exact checkout. MIN's own entry for this
    # checkout makes way for Weles's; an entry the user edited or one for another checkout stays.
    apps = Path(os.environ.get("XDG_DATA_HOME") or Path.home() / ".local/share") / "applications"
    index = apps / "revish-files.desktop"
    entry = apps / "revish-weles.desktop"
    old = apps / "revish-min.desktop"
    template = (dest / "integrations/applications/revish-weles.desktop").read_text()
    if old.is_file() and not old.is_symlink() and f"Exec=sh {dest}/scripts/app.sh min %F" in old.read_text().splitlines():
        old.unlink()
        if not entry.exists() and not entry.is_symlink():
            with entry.open("x") as f:
                f.write(template.replace("@ROOT@", str(dest)))
        return
    if not index.is_file() or entry.exists() or entry.is_symlink():
        return
    if f"Exec=sh {dest}/scripts/app.sh files %u" not in index.read_text().splitlines():
        return
    with entry.open("x") as f:
        f.write(template.replace("@ROOT@", str(dest)))


def sync_files(dest, files, changes, config, installed, build_fs):
    if "tools/apps/weles.cpp" in files:
        editor = dest / "bin/revish-weles"
        if editor.is_symlink() or not editor.resolve().is_relative_to(dest):
            raise SystemExit(f"Unexpected link at {editor}")
        subprocess.run(["sh", ROOT / "scripts/build-apps.sh", "--if-stale", "--only", "weles"], check=True)
        if changes != plan(dest, files):
            raise SystemExit("Destination changed during the build")
        editor.parent.mkdir(exist_ok=True)
        if not editor.exists() or editor.read_bytes() != (ROOT / "bin/revish-weles").read_bytes():
            copy(ROOT / "bin/revish-weles", editor)
    if "tools/apps/nox.cpp" in files:
        nox = dest / "bin/revish-nox"
        if nox.is_symlink() or not nox.resolve().is_relative_to(dest):
            raise SystemExit(f"Unexpected link at {nox}")
        subprocess.run(["sh", ROOT / "scripts/build-apps.sh", "--if-stale", "--only", "nox"], check=True)
        if changes != plan(dest, files):
            raise SystemExit("Destination changed during the build")
        nox.parent.mkdir(exist_ok=True)
        if not nox.exists() or nox.read_bytes() != (ROOT / "bin/revish-nox").read_bytes():
            copy(ROOT / "bin/revish-nox", nox)
    binary = dest / "bin/zoriafs"
    if build_fs:
        if binary.is_symlink() or not binary.resolve().is_relative_to(dest):
            raise SystemExit(f"Unexpected link at {binary}")
        subprocess.run(["sh", ROOT / "scripts/build-fs.sh", "--if-stale"], check=True)
        if changes != plan(dest, files) or installed != fish_copies(config):
            raise SystemExit("Destination changed during the build")
        binary.parent.mkdir(exist_ok=True)
        if not binary.exists() or binary.read_bytes() != (ROOT / "bin/zoriafs").read_bytes():
            copy(ROOT / "bin/zoriafs", binary)
    for name in changes:
        (dest / name).parent.mkdir(parents=True, exist_ok=True)
        copy(ROOT / name, dest / name)
    # Preserve edits, user sessions and the Kate cache. Retire only our previous sources.
    if "tools/apps/weles.cpp" in files:
        sync_min_entry(dest)
        sync_weles_icons(dest)
        sync_min_command(dest)
    if "tools/helper/install.cpp" in files and "tools/apps/weles.cpp" in files and "shell.qml" in files:
        for name, digest in RETIRED_ACME.items():
            target = dest / name
            if (target.is_file() and target.resolve() == target
                    and hashlib.sha256(target.read_bytes()).hexdigest() == digest):
                target.unlink()
    # Retire only identical stock effects after the updated shell has been copied.
    if "shell.qml" in files and "services/Notifs.qml" in files:
        for name, digest in RETIRED_SFX.items():
            target = dest / name
            if (target.is_file() and not target.is_symlink() and target.resolve() == target
                    and hashlib.sha256(target.read_bytes()).hexdigest() == digest):
                target.unlink()
    for target, source in installed.items():
        copy(source, target)
    if "scripts/zoria.fish" in files:
        sync_zoria_rename(dest, config)


def preset_fonts(ipc):
    # Apply just typography, without switching the preset (which resets other edits).
    name = json.loads(read(*ipc, "get", "config.presetName"))
    for source in FILES:
        if not source.startswith("presets/"):
            continue
        preset = json.loads((ROOT / source).read_text())
        if not isinstance(preset, dict) or preset.get("name") != name:      # presets/index.json is the list
            continue
        for key, value in preset["values"].items():
            if not (key.startswith("theme.font") or key == "theme.terminalFont"):
                continue
            if read(*ipc, "setting", key, json.dumps(value)) != "true" or json.loads(read(*ipc, "get", key)) != value:
                raise SystemExit(f"Could not apply {key}")
        print(f"Applied typography from {name}")
        return
    print(f"Keeping the current fonts for {name}")


class Display:
    def __init__(self, plain=False):
        self.tty = not plain and sys.stdout.isatty() and os.environ.get("TERM") != "dumb"
        self.color = self.tty and not os.environ.get("NO_COLOR")

    def paint(self, code, text):
        return f"\033[{code}m{text}\033[0m" if self.color else text

    def header(self, dest, check):
        if not self.tty:
            return
        badge = self.paint("1;48;2;242;140;40;38;2;20;16;10", " ZORIA ")
        print(f"\n{badge}  {'PREVIEW' if check else 'LIVE SYNC'}")
        print(self.paint("2", "─" * min(72, shutil.get_terminal_size().columns - 1)))
        print("  Source   ", ROOT)
        print("  Target   ", dest, flush=True)

    def stage(self, number, title):
        if self.tty:
            print(self.paint("1;38;2;242;140;40", f"  {number:02}/05  ") + title, flush=True)

    def summary(self, changes, dest):
        if not self.tty:
            print(f"{len(changes)} files to update in {dest}", flush=True)
            return
        print("  Changes  ", len(changes), "file" if len(changes) == 1 else "files")
        groups = Counter(Path(name).parts[0] if "/" in name else "root" for name in changes)
        columns = max(1, min(4, (shutil.get_terminal_size().columns - 3) // 17))
        items = [f"{key:<10} {n:>3}" for key, n in sorted(groups.items())]
        for offset in range(0, len(items), columns):
            print(self.paint("2", "  " + "   ".join(items[offset:offset + columns])))
        print(flush=True)

    def done(self, message):
        print(self.paint("1;32", "  ✓  " + message) if self.tty else message, flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path, nargs="?", help="default: running ZORIA checkout on this display")
    parser.add_argument("--sddm", action="store_true", help="activate the preset login theme after verified sync (sudo)")
    parser.add_argument("--plain", action="store_true", help="omit terminal styling and progress")
    parser.add_argument("--list", action="store_true", help="list changed files without copying")
    parser.add_argument("--check", action="store_true", help="compare only")
    parser.add_argument("--preset-fonts", action="store_true",
                        help="replace current font families and sizes with the defaults of the active ATTACHE or WONDERLAND preset")
    scope = parser.add_mutually_exclusive_group()
    scope.add_argument("--repair-qml", action="store_true", help="restore silent QML compatibility types without desktop IPC")
    scope.add_argument("--repair-login", action="store_true", help="repair only the login scripts in a specified checkout, without desktop IPC")
    scope.add_argument("--weles-only", action="store_true", help="sync Weles and its launcher icons without updating the shell")
    scope.add_argument("--roadmap-update", action="store_true", help="sync Weles, SIPHON, presets, rabbit, CLI and launcher without desktop IPC")
    scope.add_argument("--panel-update", action="store_true", help="sync INDEX, the ATTACHE panel and launchers only")
    scope.add_argument("--desktop-update", action="store_true", help="sync desktop terminals, cards, hare, avatars and CLI, then reload")
    scope.add_argument("--desktop-menu", "--terminals-only", dest="desktop_menu", action="store_true", help="sync the desktop menu, editor and workspace terminals")
    scope.add_argument("--fs-only", action="store_true", help="build and sync only zoriafs, the shell bridge and fish")
    scope.add_argument("--fish-only", action="store_true", help="repair the zoria CLI and installed fish integration without reloading the shell")
    parser.add_argument("--sonar", action="store_true", help="include the FATHOM panel and notifications in --fs-only")
    args = parser.parse_args()
    if args.sonar and not args.fs_only:
        parser.error("--sonar requires --fs-only")
    if (args.repair_qml or args.repair_login or args.fish_only or args.fs_only or args.desktop_menu or args.desktop_update or args.panel_update or args.roadmap_update or args.weles_only) and (args.sddm or args.preset_fonts):
        parser.error("a scoped sync cannot change fonts or SDDM")
    if args.repair_login and not args.destination:
        parser.error("--repair-login requires the installed checkout path")
    dest = args.destination.resolve() if args.destination else running_checkout()
    ui = Display(args.plain)
    preview = args.check or args.list
    ui.header(dest, preview)
    config = Path(os.environ.get("REVISH_BASE_CONFIG_HOME") or os.environ.get("XDG_CONFIG_HOME") or Path.home() / ".config")
    files = FISH if args.fish_only else FS_FILES if args.fs_only else FILES
    if args.sonar:
        files = files + SONAR
    if args.desktop_menu:
        files = DESKTOP_MENU
    if args.desktop_update:
        files = DESKTOP_UPDATE
    if args.repair_login:
        files = LOGIN_FILES
    if args.repair_qml:
        files = list(COMPAT_QML)
    if args.panel_update:
        files = list(dict.fromkeys(PRESET_MEMORY + SIPHON_FILES + list(PREVIOUS_PANEL) + [
            "tools/apps/files_drive.hpp", "modules/desktop/DesktopIcons.qml", "shell.qml"]))
    if args.roadmap_update:
        files = EDITOR_SOURCES + SIPHON_FILES + PRESET_MEMORY + RABBIT_FILES + FS_FILES + [
            "modules/launcher/LookingGlassLauncher.qml", "presets/looking-glass.json",
            "scripts/build-apps.sh", "tools/helper/install.cpp", "integrations/applications/revish-weles.desktop"]
        files = list(dict.fromkeys(files + NOX_FILES))
    if args.weles_only:
        files = EDITOR_SOURCES + ["scripts/build-apps.sh", "tools/helper/install.cpp", "integrations/applications/revish-weles.desktop"]
    changes = plan(dest, files)
    installed = {} if args.weles_only or args.panel_update or args.repair_qml or args.desktop_menu or args.repair_login else fish_copies(config)
    build_fs = args.fs_only or args.desktop_update or args.roadmap_update or (files is FILES and (dest / "bin/zoriafs").exists())
    ui.summary(changes, dest)
    if "tools/apps/nox.cpp" in files:
        print("  Build and compare bin/revish-nox before copying")
    if args.panel_update:
        print("  Build and compare bin/revish-files (INDEX)")
    if "tools/apps/weles.cpp" in files:
        print("  Build Weles, add its launcher and link ~/.local/bin/weles and ~/.local/bin/min if available")
    if build_fs:
        print("  Build and compare bin/zoriafs before copying")
    if installed:
        print(f"  {len(installed)} installed fish files to update")
    if args.sddm:
        print("  SDDM     ZORIA login theme after sync (sudo)")
    if preview:
        if args.list:
            for name in changes + list(map(str, installed)):
                print("  " + name)
        if ui.tty:
            ui.done("Preview complete. No files copied.")
        return
    if args.repair_qml:
        for name in changes:
            (dest / name).parent.mkdir(parents=True, exist_ok=True)
            copy(ROOT / name, dest / name)
        if plan(dest, files):
            raise SystemExit("QML repair verification failed")
        # A file that was missing at load time may not itself have a watcher.
        entry = dest / "shell.qml"
        if changes and not entry.is_symlink():
            entry.touch(exist_ok=True)
        ui.done("Silent QML types verified. Reload requested through the shell file watcher.")
        return
    if args.repair_login:
        if not os.access(dest / "bin/revish-helper", os.X_OK):
            raise SystemExit("Missing revish-helper. Build it in the installed checkout first.")
        if not os.access(dest / "scripts", os.W_OK):
            raise SystemExit(f"Cannot write {dest / 'scripts'}. No files copied.")
        for name in changes:
            subprocess.run(["sh", "-n", ROOT / name], check=True)
        for name in changes:
            copy(ROOT / name, dest / name)
        ui.done("Login scripts verified. Changes take effect at next login.")
        return
    if args.roadmap_update or args.weles_only:
        sync_files(dest, files, changes, config, installed, build_fs)
        ui.done("Update synced. Reopen Weles after saving any edits.")
        return
    if args.panel_update:
        index_bin = dest / "bin/revish-files"
        if index_bin.is_symlink() or not index_bin.resolve().is_relative_to(dest):
            raise SystemExit(f"Unexpected link at {index_bin}")
        subprocess.run(["sh", ROOT / "scripts/build-apps.sh", "--if-stale", "--only", "files"], check=True)
        if changes != plan(dest, files):
            raise SystemExit("Destination changed during the build")
        index_bin.parent.mkdir(exist_ok=True)
        for name in changes:
            (dest / name).parent.mkdir(parents=True, exist_ok=True)
            copy(ROOT / name, dest / name)
        if not index_bin.exists() or index_bin.read_bytes() != (ROOT / "bin/revish-files").read_bytes():
            copy(ROOT / "bin/revish-files", index_bin)
        ui.done("INDEX, panel and launchers synced. Use Reload Shell if file watching is disabled.")
        return
    if args.desktop_menu:
        sync_helper(dest, files, changes)
        for name in changes:
            (dest / name).parent.mkdir(parents=True, exist_ok=True)
            copy(ROOT / name, dest / name)
        ui.done("Desktop menu and terminals synced. Use Reload Shell if file watching is disabled.")
        return
    if args.fish_only or args.fs_only:
        sync_files(dest, files, changes, config, installed, build_fs)
        ui.done("Sync complete. Open a new fish shell to refresh loaded functions and completions.")
        return
    ui.stage(1, "Connect to Quickshell")
    ipc = ["qs", "-p", str(dest), "ipc", "call", "action"]
    try:
        before = json.loads(read(*ipc, "inspect"))
    except subprocess.CalledProcessError as e:
        raise SystemExit(f"Cannot reach Quickshell. No files copied. {e.output.strip()}") from None
    if "tools/imaging/imaging.cpp" in changes:
        target = dest / "bin/revish-imaging"
        if target.is_symlink() or not target.resolve().is_relative_to(dest):
            raise SystemExit(f"Unexpected link at {target}")
        subprocess.run(["sh", ROOT / "scripts/build-imaging.sh", "--if-stale"], check=True)
        if changes != plan(dest, files):
            raise SystemExit("Destination changed during the build")
        copy(ROOT / "bin/revish-imaging", target)
    backend = before["backend"]
    if backend == "wayfire" and any(name.startswith("integrations/wayfire/revish-deco/") for name in changes):
        subprocess.run(["sh", ROOT / "scripts/build-wayfire-deco.sh"], check=True)
        print("Log back into Wayfire to load the updated window controls.")
    if args.desktop_update:
        ui.stage(2, "Build helpers and sync desktop components")
        sync_helper(dest, files, changes)
        sync_files(dest, files, changes, config, installed, build_fs)
    else:
        if backend not in ("wayfire", "hyprland"):
            raise SystemExit(f"Unsupported session: {backend}")
        preset = (config / "revish/preset").read_text().strip()
        ui.stage(2, f"Build helper   ·   {backend} / {preset}")
        subprocess.run(["sh", ROOT / "scripts/build-helper.sh", "--if-stale"], check=True)
        if changes != plan(dest) or installed != fish_copies(config):
            raise SystemExit("Destination changed during the build")
        ui.stage(3, f"Copy {len(changes)} files and helper")
        sync_files(dest, files, changes, config, installed, build_fs)
        helper = dest / "bin/revish-helper"
        copy(ROOT / "bin/revish-helper", helper)
        ui.stage(4, "Apply configuration and reload")
        subprocess.run([helper, "apply", backend, preset], check=True)
        if backend == "hyprland":
            subprocess.run(["hyprctl", "reload"], check=True)
    # Automatic file watching may already be reloading the shell during this call.
    subprocess.run([*ipc, "run", "ui:reload"], timeout=10, check=False)
    ui.stage(5, "Verify shell and settings")
    for _ in range(40):
        time.sleep(0.25)
        try:
            after = json.loads(read(*ipc, "inspect"))
        except (subprocess.CalledProcessError, json.JSONDecodeError):
            continue
        if after["loadedAt"] > before["loadedAt"] and after["backend"] == backend and after.get("settingsReady"):
            if after.get("settingsError"):
                raise SystemExit("Shell reloaded with read-only settings. " + after["settingsError"])
            if args.preset_fonts:
                preset_fonts(ipc)
            if args.sddm:
                subprocess.run(["sh", dest / "scripts/install-sddm.sh", "--apply", preset], check=True)
            ui.done(f"Reloaded {dest} on {backend}")
            if any(name in changes for name in ("scripts/session.sh", "scripts/labwc-session.sh", "scripts/session-common.sh")):
                print("  Session supervisor changes take effect at next login.")
            return
    raise SystemExit("Files updated, shell reload not confirmed")


if __name__ == "__main__":
    try:
        main()
    except (OSError, subprocess.SubprocessError, json.JSONDecodeError) as error:
        raise SystemExit(f"Sync stopped. {error}") from None
