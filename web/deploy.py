"""Uploads a package of web/build.py to canlogger.csselectronics.com (ONE.com, SFTP). Manual step, run on purpose.

  python web/deploy.py [--work C:/tmp/pjw-cansub] <remote dir under canlogger/>   e.g. tools/plotjuggler-test
  python web/deploy.py --live                                                     -> tools/plotjuggler (the public build)
  python web/deploy.py tools/plotjuggler-test --test-preset 97622d1f-eth.local   + presets/ streaming that CANsub, for
                                                                             check.py --url ...?preset=cansub

Needs paramiko and the ONE_ENDPOINT / ONE_USER / ONE_PASSWORD environment variables. Files are uploaded over the
existing ones; the assets/ names carry a content hash, so old ones stay until removed by hand. Test a staging dir
(load check + a CANsub stream, web/README.md) before --live.
"""
import argparse, os, posixpath, sys
from pathlib import Path

BASE = "/customers/1/0/c/csselectronics.com/httpd.www/canlogger"
LIVE = "tools/plotjuggler"


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("remote", nargs="?", help="directory under canlogger/, e.g. tools/plotjuggler-test")
    ap.add_argument("--live", action="store_true", help=f"upload to canlogger/{LIVE}/")
    ap.add_argument("--work", default="C:/tmp/pjw-cansub")
    ap.add_argument("--test-preset", metavar="HOST", help="staging only: add presets/ streaming CAN1 of HOST")
    a = ap.parse_args()
    remote = LIVE if a.live else a.remote
    if not remote or (remote.strip("/") == LIVE and not a.live):
        sys.exit("give a staging dir, or --live for the public build")
    if a.test_preset and remote.strip("/") == LIVE:
        sys.exit("--test-preset is for staging only")
    local = Path(a.work) / "deploy"
    if not (local / "index.html").exists() or not (local / ".htaccess").exists():
        sys.exit(f"{local} is not a web/build.py package")

    import paramiko
    t = paramiko.Transport((os.environ["ONE_ENDPOINT"], 22))
    t.connect(username=os.environ["ONE_USER"], password=os.environ["ONE_PASSWORD"])
    s = paramiko.SFTPClient.from_transport(t)
    target = posixpath.join(BASE, remote.strip("/"))

    def mkdirs(path):
        cur = BASE
        for part in path[len(BASE):].strip("/").split("/"):
            cur += "/" + part
            try:
                s.stat(cur)
            except IOError:
                s.mkdir(cur)

    n = 0
    for root, _, files in os.walk(local):
        rel = os.path.relpath(root, local).replace("\\", "/")
        rdir = target if rel == "." else posixpath.join(target, rel)
        mkdirs(rdir)
        for f in files:
            s.put(os.path.join(root, f), posixpath.join(rdir, f))
            n += 1
    if a.test_preset:
        sys.path.insert(0, str(Path(__file__).parent))
        from check import test_presets
        for rel, text in test_presets(a.test_preset).items():
            path = posixpath.join(target, "presets", rel)
            mkdirs(posixpath.dirname(path))
            with s.open(path, "w") as f:
                f.write(text)
            n += 1
    s.close()
    t.close()
    print(f"uploaded {n} files -> https://canlogger.csselectronics.com/{remote.strip('/')}/")


if __name__ == "__main__":
    main()
