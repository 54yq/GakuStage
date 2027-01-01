"""The two Stage ZIP paths must not ship decoded exam audio, even on upgrades."""
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
from zipfile import ZipFile
from package_minimal_update import assemble
from stage_audio_payload import check_exam_payload
from stage_licenses import license_files


def main():
    with TemporaryDirectory() as directory:
        tmp = Path(directory)
        old, new = tmp/'old.zip', tmp/'new.zip'
        payload = tmp/'test.bin'
        payload.write_bytes(b'fixture')
        (tmp/'stage_octo_objects.tsv').write_bytes(b'fixture')
        forbidden = ['GakuStage/Assets/sud_bgm_produce_audition-01.wav',
                     'GakuStage.Assets/SUD_BGM_PRODUCE_2ND-AUDITION-001.LOOP']
        for path in forbidden:
            try:
                check_exam_payload([path])
            except ValueError:
                continue
            raise AssertionError(path)
        worker = "GakuStage/Prepare/stage_timeline_delta.py"
        with ZipFile(old, 'w') as archive:
            archive.writestr(worker, b"old timeline selectors")
            for path in forbidden + ['GakuStage/Assets/other.wav']:
                archive.writestr(path, b'fixture')
        (tmp / "version.txt").write_text("2.1.0")
        args = SimpleNamespace(previous=old, dll=payload, ui=tmp)
        assemble(args, license_files(), payload, lambda _: (),
                 {'GakuStage.Assets/': 'GakuStage/Assets/'}, new)
        with ZipFile(new) as archive:
            check_exam_payload(archive.namelist())
            assert archive.namelist().count(worker) == 1
            assert archive.read("GakuStage/Prepare/stage_update.py") == Path(__file__).with_name("stage_update.py").read_bytes()
            assert archive.read(worker) == Path(__file__).with_name("stage_timeline_delta.py").read_bytes()
            assert b"blob/v2.1.0/README.md" in archive.read("GakuStage/安装实例.md")
            assert 'GakuStage/Assets/other.wav' in archive.namelist()
        print('PASS exam payload rejection and legacy ZIP upgrade')


if __name__ == '__main__':
    main()
