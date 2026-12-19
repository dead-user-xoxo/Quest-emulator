"""Exercise the real settings command in fresh processes, without accounts/devices."""
import json
import os
import platform
from pathlib import Path
import subprocess
import sys
import tempfile
import zipfile

binary = str(Path(sys.argv[1]).resolve())
probe = Path(binary).with_name("questemulator_passthrough_launch_probe" + Path(binary).suffix)
with tempfile.TemporaryDirectory(prefix="questemulator-settings-cli-") as temporary:
    root = Path(temporary)
    (root / "settings.json").write_text(json.dumps({"checkForUpdates": False, "addGamesToSteam": False}))
    env = dict(os.environ, QUESTEMULATOR_DATA_DIR=temporary)
    def command(*args):
        result = subprocess.run([binary, "--offline", "--json", *args], env=env,
                                capture_output=True, text=True, timeout=30)
        assert result.returncode == 0, result.stdout + result.stderr
        return json.loads(result.stdout)
    def run(*args):
        return command("settings", *args)
    assert run()["passthrough"] is True  # on by default
    frame = sys.platform == "linux" and platform.machine() == "aarch64"
    assert run()["mirror"] == ("off" if frame else "cropped") and run()["mirror-eye"] == "left"
    run("set", "mirror-eye", "right")
    run("set", "mirror", "full")
    assert run()["mirror"] == "full" and run()["mirror-eye"] == "right"
    saved = json.loads((root / "settings.json").read_text())["display"]
    assert saved["mirror"] == "full" and saved["mirrorEye"] == "right"
    run("set", "mirror-eye", "left")
    assert json.loads((root / "settings.json").read_text())["display"]["mirrorEye"] == "left"
    # The game's audio on the PC: off by default (older settings have no key).
    assert run()["pc-audio"] == "off"
    run("set", "pc-audio", "on")
    assert run()["pc-audio"] == "on"
    assert json.loads((root / "settings.json").read_text())["display"]["pcAudio"] == "on"
    run("set", "pc-audio", "off")
    assert json.loads((root / "settings.json").read_text())["display"]["pcAudio"] == "off"
    bad = subprocess.run([binary, "--offline", "--json", "settings", "set", "pc-audio", "loud"], env=env,
                         capture_output=True, text=True, timeout=30)
    assert bad.returncode != 0 and run()["pc-audio"] == "off"
    install = root / "games" / "org.questemulator.passthrough" / "1"
    install.mkdir(parents=True)
    with zipfile.ZipFile(install / "fixture.apk", "w") as apk:
        apk.writestr("AndroidManifest.xml", bytes.fromhex("0300080008000000"))
    (install / "plan.json").write_text(json.dumps({
        "source": "import", "package": "org.questemulator.passthrough", "versionCode": 1,
        "files": [{"name": "fixture.apk", "kind": "apk", "size": (install / "fixture.apk").stat().st_size}],
    }))
    run("set", "games-folder", str(root / "games"))
    env["QUESTEMULATOR_RUNTIME"] = str(probe)  # the runtime is not a setting; development names another one
    for value in ("off", "on", "off"):
        run("set", "passthrough", value)
        assert run()["passthrough"] == (value == "on")
        saved = json.loads((root / "settings.json").read_text())
        assert saved["mixedReality"] == (value == "on") and "passthrough" not in saved
        assert saved["checkForUpdates"] is False and saved["addGamesToSteam"] is False
        # Contradictory inherited values must lose to the explicit launch setting.
        env["QUESTEMULATOR_PASSTHROUGH"] = "0" if value == "on" else "1"
        result = command("play", "org.questemulator.passthrough", "--as", "local")
        assert result["exitCode"] == 0, result
        assert json.loads((install / "launch-options.json").read_text())["passthrough"] == ("1" if value == "on" else "0")
    # QUESTEMULATOR_PC_AUDIO reaches the runtime: the global choice, then a game's own over it.
    def launched_pc_audio():
        env["QUESTEMULATOR_PC_AUDIO"] = "inherited"  # the launcher's value wins
        result = command("play", "org.questemulator.passthrough", "--as", "local")
        assert result["exitCode"] == 0, result
        return json.loads((install / "launch-options.json").read_text())["pcAudio"]
    assert launched_pc_audio() == "off"
    run("set", "pc-audio", "on")
    assert launched_pc_audio() == "on"
    run("set", "pc-audio", "off")
    settings = json.loads((root / "settings.json").read_text())
    settings["gameDisplay"] = {"org.questemulator.passthrough": {"pcAudio": "on"}}
    (root / "settings.json").write_text(json.dumps(settings))
    assert launched_pc_audio() == "on"
    env.pop("QUESTEMULATOR_PC_AUDIO")
    # QUESTEMULATOR_STATS_OVERLAY reaches the runtime: off by default, the global choice, then a game's own.
    def launched_overlay():
        env["QUESTEMULATOR_STATS_OVERLAY"] = "inherited"  # the launcher's value wins
        result = command("play", "org.questemulator.passthrough", "--as", "local")
        assert result["exitCode"] == 0, result
        return json.loads((install / "launch-options.json").read_text())["overlay"]
    assert launched_overlay() == "off"
    run("set", "overlay", "on")
    assert launched_overlay() == "on"
    run("set", "overlay", "off")
    settings = json.loads((root / "settings.json").read_text())
    settings["gameDisplay"] = {"org.questemulator.passthrough": {"overlay": "on"}}
    (root / "settings.json").write_text(json.dumps(settings))
    assert launched_overlay() == "on"
    env.pop("QUESTEMULATOR_STATS_OVERLAY")
    # QUESTEMULATOR_TEXTURE_COMPRESSION(_THRESHOLD) reach the runtime: the global choice, then a
    # game's own over it. Always is the runtime's default and sets neither.
    env.pop("QUESTEMULATOR_TEXTURE_COMPRESSION", None)
    env.pop("QUESTEMULATOR_TEXTURE_COMPRESSION_THRESHOLD", None)
    def launched_textures(compression, threshold, game):
        settings = json.loads((root / "settings.json").read_text())
        settings["textureCompression"], settings["textureCompressionThreshold"] = compression, threshold
        settings["gameDisplay"] = {"org.questemulator.passthrough": game}
        (root / "settings.json").write_text(json.dumps(settings))
        result = command("play", "org.questemulator.passthrough", "--as", "local")
        assert result["exitCode"] == 0, result
        options = json.loads((install / "launch-options.json").read_text())
        return options["textureCompression"], options["textureCompressionThreshold"]
    assert launched_textures(0, 50, {}) == ("missing", "missing")
    assert launched_textures(1, 75, {}) == ("auto", "75")
    assert launched_textures(2, 50, {}) == ("never", "missing")
    assert launched_textures(2, 50, {"textureCompression": "always"}) == ("missing", "missing")
    assert launched_textures(0, 50, {"textureCompression": "never"}) == ("never", "missing")
    assert launched_textures(0, 25, {"textureCompression": "auto"}) == ("auto", "25")
    assert launched_textures(2, 25, {"textureCompression": "auto", "textureCompressionThreshold": 90}) == ("auto", "90")
    # Older settings, without a game's choice, load and launch unchanged.
    assert launched_textures(1, 50, {"pcAudio": "on"}) == ("auto", "50")
    settings = json.loads((root / "settings.json").read_text())
    assert settings["textureCompression"] == 1 and settings["textureCompressionThreshold"] == 50
    # A one-shot launch must finish its backup before the CLI exits.
    saves = root / "data/users/local/org.questemulator.passthrough/files"
    saves.mkdir(parents=True, exist_ok=True)
    (saves / "slot").write_text("first")
    backups = root / "data/save-backups/local/org.questemulator.passthrough"
    assert not backups.exists()
    settings["saveBackupDays"] = {"local/org.questemulator.passthrough": 1}
    (root / "settings.json").write_text(json.dumps(settings))
    command("play", "org.questemulator.passthrough", "--as", "local")
    (saves / "slot").write_text("second")
    command("play", "org.questemulator.passthrough", "--as", "local")
    copies = list(backups.glob("* automatic/private/files/slot"))
    assert len(copies) == 1 and copies[0].read_text() == "first"
    run("set", "steam-frame-passthrough", "on")  # legacy command remains usable
    assert run()["passthrough"] is True
print("PASS saved mixed reality, PC audio, performance overlay and texture compression settings and actual launcher-to-child environment")
