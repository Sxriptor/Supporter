# Imports SoundSource/*.wav to /Game/Gunship/Sounds, over what is there, if the .wav is newer. With the editor closed:
#   UnrealEditor-Cmd.exe <full path>/Gunship.uproject -run=pythonscript -script=<full path>/Tools/Sound/import_sounds.py
# Needs PythonScriptPlugin, or add -EnablePlugins=PythonScriptPlugin.
import glob
import os

import unreal

FOLDER = "/Game/Gunship/Sounds"
SOURCE = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "SoundSource")


def is_loop(name):
    # The same rule as GameAudio::IsLoop
    return name.endswith("_loop") or name.startswith("music_") or name.startswith("amb_")


def import_one(path):
    name = os.path.splitext(os.path.basename(path))[0]
    factory = unreal.SoundFactory()
    factory.set_editor_property("auto_create_cue", False)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", FOLDER)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", False)
    task.set_editor_property("factory", factory)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

    # Asked of the task, since an old asset of that name would hide a failed import
    if not task.get_editor_property("imported_object_paths"):
        raise RuntimeError("nothing was imported")
    asset_path = FOLDER + "/" + name
    wave = unreal.EditorAssetLibrary.load_asset(asset_path)
    if not isinstance(wave, unreal.SoundWave):
        raise RuntimeError("not a sound wave")
    wave.set_editor_property("looping", is_loop(name))
    if not unreal.EditorAssetLibrary.save_asset(asset_path, only_if_is_dirty=False):
        raise RuntimeError("could not be saved")
    return wave


def is_new(path):
    name = os.path.splitext(os.path.basename(path))[0]
    asset = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()), "Gunship", "Sounds", name + ".uasset")
    return not os.path.exists(asset) or os.path.getmtime(asset) < os.path.getmtime(path)


def main():
    files = [path for path in sorted(glob.glob(os.path.join(SOURCE, "*.wav"))) if is_new(path)]
    failed = 0
    for path in files:
        try:
            wave = import_one(path)
            unreal.log("SOUND ok %s, %.2f s%s" % (wave.get_name(), wave.get_editor_property("duration"), ", loop" if is_loop(wave.get_name()) else ""))
        except Exception as error:
            failed += 1
            unreal.log_error("SOUND failed %s: %s" % (os.path.basename(path), error))
    unreal.log("SOUND done: %d of %d imported from %s" % (len(files) - failed, len(files), SOURCE))


main()
