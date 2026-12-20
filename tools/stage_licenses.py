"""Required notices for every Stage binary distribution."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
REQUIRED = ('LICENSE', 'THIRD_PARTY_NOTICES.md', 'include/GakuMotion-LICENSE.txt', 'include/burst-bridge/LICENSE', 'include/burst-bridge/NOTICE', 'src/CameraInput-LICENSE.txt', 'licenses/react/LICENSE', 'licenses/react-dom/LICENSE', 'licenses/scheduler/LICENSE', 'include/ScreenshotManager/LICENSE', 'include/VideoExporter/LICENSE', 'licenses/NVIDIA.txt')

REQUIRED += ('licenses/GakuLoader-API-MIT.txt', 'licenses/Localify-GPL.txt')

def license_files(root=ROOT):
    result = {}
    for name in REQUIRED:
        path = root / name
        if not path.is_file() or not path.read_bytes().strip():
            raise ValueError(f"Missing or empty notice: {name}")
        if name == "LICENSE" and b"GNU AFFERO GENERAL PUBLIC LICENSE" not in path.read_bytes():
            raise ValueError("Expected AGPLv3")
        result["GakuStage/licenses/" + name] = path
    return result


def check_licenses(archive):
    names = [n.casefold().replace("\\", "/") for n in archive.namelist()]
    for name in names:
        if name.startswith(("gakustage/externalstage/", "gakustage.externalstage/")) or name.endswith(
                ("/meni-shuki-rush.bundle", "/meni-shuki-rush-scene.bundle")):
            raise ValueError(f"External stage content in release: {name}")
    for name, path in license_files().items():
        if names.count(name.casefold()) != 1 or archive.read(name) != path.read_bytes():
            raise ValueError(f"Invalid packaged license: {name}")
