"""Builds PlotJuggler's browser app (WebAssembly) with this repo's plugins, from upstream sources.

  python web/build.py [--work C:/tmp/pjw-cansub] [--qt C:/tmp/pjw-qt/6.12.0] [--emsdk C:/Users/marti/tools/emsdk]
                      [--path <dir with cmake 3.x and ninja>] [--jobs 8] [--from prepare|configure|build|package]

Steps (all in --work, outside the repo):
  prepare    PlotJuggler at web/pins.json, with the edits in patch_plotjuggler() committed locally; the
             pj-official-plugins tree at this repo's pin (cmake/pj_official_plugins.cmake) with this repo's plugins
             (PLUGIN_DIRS) copied in.
  configure  The Qt wasm_multithread kit + Emscripten configure of PlotJuggler's wasm-ci.yml, with the plugins tree
             passed as FETCHCONTENT_SOURCE_DIR_PJ_OFFICIAL_PLUGINS.
  build      pj_app.
  package    deploy/: scripts/package_wasm.mjs, the GPL source offer (wasm_source_offer.mjs --links, then naming this
             repo for written requests and the plugin source), this repo's archive in deploy/sources/, the .htaccess.

Upload is a separate, manual step: web/deploy.py. See web/README.md.
"""
import argparse, hashlib, json, os, re, shutil, subprocess, sys, tarfile, urllib.request
from datetime import datetime, timezone
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
WEB = REPO / "web"
REPO_URL = "https://github.com/CSS-Electronics/plotjuggler-cansub"
ISSUES = REPO_URL + "/issues"
STEPS = ["prepare", "configure", "build", "package"]
PLUGIN_DIRS = ["data_stream_cansub", "data_load_can_csv"]


def run(cmd, cwd=None, env=None):
    cmd = [str(c) for c in cmd]
    print("+", " ".join(cmd), flush=True)
    subprocess.run(cmd, cwd=cwd, env=env, check=True)


def out(cmd, cwd=None):
    return subprocess.run([str(c) for c in cmd], cwd=cwd, capture_output=True, text=True, check=True).stdout.strip()


def fail(msg):
    sys.exit("ERROR: " + msg)


# ---------------------------------------------------------------- pins

def read_pins():
    pj = json.loads((WEB / "pins.json").read_text())
    plugins = (REPO / "cmake" / "pj_official_plugins.cmake").read_text()
    repo = re.search(r'set\(PJ_PLUGINS_REPOSITORY "([^"]+)"', plugins).group(1)
    commit = re.search(r'set\(PJ_PLUGINS_COMMIT "([0-9a-f]{40})"', plugins).group(1)
    owner_name = re.match(r"https://github\.com/([^/]+/[^/.]+)", repo).group(1)
    sdk = re.search(r"NAME c_cpp_sdk_cansub\s+URL (\S+)\s+URL_HASH SHA256=([0-9a-f]{64})",
                    (REPO / "data_stream_cansub" / "CMakeLists.txt").read_text())
    manifest, csv = (json.loads((REPO / d / "manifest.json").read_text()) for d in PLUGIN_DIRS)
    return {
        "plotjuggler": pj["plotjuggler"]["repository"], "plotjuggler_commit": pj["plotjuggler"]["commit"],
        "qt": pj["qt"],
        "plugins": owner_name, "plugins_commit": commit,
        "plugins_url": f"https://codeload.github.com/{owner_name}/tar.gz/{commit}",
        "sdk_url": sdk.group(1), "sdk_sha256": sdk.group(2),
        "plugin_version": manifest["version"], "csv_loader_version": csv["version"],
    }


def compare_plugin_pins(upstream_commit, p):
    """How this repo's plugins pin relates to the one PlotJuggler pins (the other plugins in the app come from ours)."""
    url = (f"https://api.github.com/repos/PlotJuggler/pj-official-plugins/compare/"
           f"{upstream_commit}...{p['plugins'].replace('/', ':')}:{p['plugins_commit']}")
    try:
        with urllib.request.urlopen(url, timeout=20) as r:
            c = json.load(r)
        print(f"plugins pin {p['plugins_commit'][:10]} vs PlotJuggler's {upstream_commit[:10]}: "
              f"{c['ahead_by']} ahead, {c['behind_by']} behind")
        if c["behind_by"]:
            print("WARNING: our plugins pin lacks commits PlotJuggler's pin has: the other plugins of the app are older "
                  "than PlotJuggler expects. Move the pin (cmake/pj_official_plugins.cmake) forward.")
    except Exception as e:  # informative only
        print("plugins pin comparison skipped:", e)


# ---------------------------------------------------------------- prepare

def download(url, target):
    if not target.exists():
        print("download", url, flush=True)
        part = target.with_suffix(".part")
        with urllib.request.urlopen(url, timeout=120) as r, open(part, "wb") as f:
            shutil.copyfileobj(r, f)
        part.rename(target)
    return hashlib.sha256(target.read_bytes()).hexdigest()


def prepare_plugins(work, p):
    """pj-official-plugins at our pin + the plugins of this checkout. Returns the tarball's SHA-256."""
    dl = work / "downloads"
    dl.mkdir(parents=True, exist_ok=True)
    tgz = dl / f"pj_official_plugins-{p['plugins_commit']}.tar.gz"
    sha = download(p["plugins_url"], tgz)
    tree = work / "pj_official_plugins"
    if tree.exists():
        shutil.rmtree(tree)
    tmp = work / "pj_official_plugins.extract"
    if tmp.exists():
        shutil.rmtree(tmp)
    with tarfile.open(tgz) as t:
        t.extractall(tmp, filter="data")
    (only,) = list(tmp.iterdir())
    only.rename(tree)
    tmp.rmdir()
    for d in PLUGIN_DIRS:
        if (tree / d).exists():
            fail(f"the plugins tree has its own {d} now: web/ may be obsolete (see web/README.md)")
        shutil.copytree(REPO / d, tree / d, ignore=shutil.ignore_patterns("build", "__pycache__"))
    return sha


def checkout_plotjuggler(src, p):
    if not (src / ".git").exists():
        run(["git", "clone", "--filter=blob:none", "--no-checkout", p["plotjuggler"], src])
    if subprocess.run(["git", "-C", src, "cat-file", "-e", p["plotjuggler_commit"] + "^{commit}"]).returncode:
        run(["git", "-C", src, "fetch", "origin", p["plotjuggler_commit"]])
    run(["git", "-C", src, "checkout", "-f", "--detach", p["plotjuggler_commit"]])
    run(["git", "-C", src, "clean", "-fdq"])
    run(["git", "-C", src, "submodule", "update", "--init", "--force", "3rdparty/Qt-Advanced-Docking"])


class Text:
    """A text file edited in place, keeping its line endings (CRLF in a Windows checkout)."""

    def __init__(self, path):
        self.path = path
        self.text = path.read_bytes().decode("utf-8")
        self.nl = "\r\n" if "\r\n" in self.text else "\n"

    def _n(self, s):
        return s.replace("\n", self.nl)

    def replace(self, old, new):
        old, new = self._n(old), self._n(new)
        if self.text.count(old) != 1:
            fail(f"{self.path.name}: anchor not found once, PlotJuggler changed: update patch_plotjuggler()\n  {old!r}")
        self.text = self.text.replace(old, new)

    def sub(self, pattern, new):
        self.text, n = re.subn(pattern, lambda m: self._n(new), self.text, flags=re.S)
        if n != 1:
            fail(f"{self.path.name}: pattern matched {n} times, PlotJuggler changed: update patch_plotjuggler()\n"
                 f"  {pattern}")

    def insert_after_line(self, prefix, lines):
        idx = [i for i, l in enumerate(self.text.split(self.nl)) if l.startswith(prefix)]
        if len(idx) != 1:
            fail(f"{self.path.name}: no single line starting {prefix!r}: update patch_plotjuggler()")
        rows = self.text.split(self.nl)
        rows[idx[0] + 1:idx[0] + 1] = lines.rstrip("\n").split("\n")
        self.text = self.nl.join(rows)

    def save(self):
        self.path.write_bytes(self.text.encode("utf-8"))


def patch_plotjuggler(src, p, plugins_sha):
    """The changes PlotJuggler needs to build our plugins into the browser app. Shrinks as PRs land upstream:
    once pj-official-plugins has them and PlotJuggler lists them, none is left (web/README.md)."""
    t = Text(src / "cmake" / "PjWasmOfficialPlugins.cmake")
    t.replace("    data_stream_foxglove_bridge\n", "    data_stream_foxglove_bridge\n    data_stream_cansub\n")
    # After data_load_csv: the first loader of a file type is the default, so other CSV files keep opening with it.
    t.replace("    data_load_mf4\n", "    data_load_mf4\n    data_load_can_csv\n")
    t.save()

    t = Text(src / "cmake" / "PjWasmDependencies.cmake")
    # The plugins tree this build uses (its source dir is given at configure time): our pin, which the source offer
    # then names. PLUGIN_DIRS are copied into it from plotjuggler-cansub.
    t.sub(r"FetchContent_Declare\(pj_official_plugins\r?\n\s+URL \S+\r?\n\s+URL_HASH SHA256=[0-9a-f]{64}\r?\n",
          "FetchContent_Declare(pj_official_plugins\n"
          "    # CSS Electronics' browser build: plotjuggler-cansub's pin, with its plugins copied in\n"
          "    # (web/build.py of https://github.com/CSS-Electronics/plotjuggler-cansub).\n"
          f"    URL {p['plugins_url']}\n"
          f"    URL_HASH SHA256={plugins_sha}\n")
    t.replace("if(PJ_WASM_WITH_CANDUMP OR PJ_WASM_WITH_BLF OR PJ_WASM_WITH_MF4)\n",
              "if(PJ_WASM_WITH_CANDUMP OR PJ_WASM_WITH_BLF OR PJ_WASM_WITH_MF4 OR PJ_WASM_WITH_CANSUB\n"
              "   OR PJ_WASM_WITH_CAN_CSV)\n")
    t.replace("    FetchContent_MakeAvailable(dbc_parser_cpp dbc_fast_float)\nendif()\n",
              "    FetchContent_MakeAvailable(dbc_parser_cpp dbc_fast_float)\nendif()\n\n"
              "if(PJ_WASM_WITH_CANSUB)\n"
              "    # data_stream_cansub's pinned CANsub C SDK (its CPM pin); the plugin compiles only the SDK's\n"
              "    # stream decoder from it.\n"
              "    FetchContent_Declare(c_cpp_sdk_cansub\n"
              f"        URL {p['sdk_url']}\n"
              f"        URL_HASH SHA256={p['sdk_sha256']}\n"
              "        DOWNLOAD_EXTRACT_TIMESTAMP TRUE\n"
              "        SOURCE_SUBDIR _pj_source_only_no_cmakelists)\n"
              "    FetchContent_MakeAvailable(c_cpp_sdk_cansub)\n"
              "endif()\n")
    t.save()

    t = Text(src / "cmake" / "PjWasmNotices.cmake")
    t.insert_after_line('  pj_wasm_notice("${output}" dbc_fast_float ',
                        '  pj_wasm_notice("${output}" c_cpp_sdk_cansub "CANsub C SDK stream decoder (in the CANsub '
                        'stream)" "MIT" LICENSE)\n'
                        '  pj_wasm_notice("${output}" c_cpp_sdk_cansub "Zephyr net_buf and CRC-32 (in the CANsub '
                        'stream)" "Apache-2.0"\n'
                        '      src/thirdparty/zephyr-4.5.0/LICENSE)\n')
    t.save()

    t = Text(src / "docs" / "WASM_DEPLOYMENT.md")
    t.insert_after_line("| `PJ_WASM_WITH_FOXGLOVE_BRIDGE` |",
                        "| `PJ_WASM_WITH_CANSUB` | `data_stream_cansub` (CSS Electronics CANsub CAN interface, over the "
                        "browser's WebSocket) |\n"
                        "| `PJ_WASM_WITH_CAN_CSV` | `data_load_can_csv` (raw CAN CSV files of the CANedge and CANsub) |\n")
    t.save()

    run(["git", "-C", src, "-c", "user.name=CSS Electronics browser build", "-c", "user.email=build@localhost",
         "commit", "-q", "-am", f"Browser build with the CANsub plugins (plotjuggler-cansub "
         f"{repo_revision()[:12]}, stream {p['plugin_version']}, CSV loader {p['csv_loader_version']})"])


def repo_revision():
    return out(["git", "-C", REPO, "rev-parse", "HEAD"])


def repo_dirty():
    return bool(out(["git", "-C", REPO, "status", "--porcelain", "--", *PLUGIN_DIRS, "cmake", "web"]))


# ---------------------------------------------------------------- toolchain

def toolchain_env(a):
    emsdk = Path(a.emsdk)
    node = next(iter(sorted(emsdk.glob("node/*/node.exe")) + sorted(emsdk.glob("node/*/bin/node"))), None)
    python = next(iter(sorted(emsdk.glob("python/*/python.exe"))), None)
    if not node:
        fail(f"no node in {emsdk}/node")
    e = os.environ.copy()
    e["EMSDK"] = str(emsdk)
    e["EMSDK_NODE"] = str(node)
    if python:
        e["EMSDK_PYTHON"] = str(python)
    extra = [p for p in (a.path or os.environ.get("PJW_PATH", "")).split(os.pathsep) if p]
    e["PATH"] = os.pathsep.join([str(emsdk), str(emsdk / "upstream" / "emscripten"), str(node.parent), *extra,
                                 e["PATH"]])
    for tool in ("cmake", "ninja", "git"):
        if not shutil.which(tool, path=e["PATH"]):
            fail(f"{tool} not found: pass --path or set PJW_PATH")
    ver = out([shutil.which("cmake", path=e["PATH"]), "--version"]).split()[2]
    print("cmake", ver, "| node", node, "| emscripten",
          (emsdk / "upstream" / "emscripten" / "emscripten-version.txt").read_text().strip())
    if int(ver.split(".")[0]) >= 4:
        print("WARNING: cmake 4 rejects some fetched dependencies' cmake_minimum_required; the tested build used 3.31")
    return e, node


def tool(env, name):
    """A tool from the build PATH (subprocess on Windows searches the parent's PATH and skips .bat)."""
    return shutil.which(name, path=env["PATH"]) or fail(f"{name} not found")


# ---------------------------------------------------------------- package

def fix_source_offer(offer, src, p, archive_name, revision):
    t = Text(offer)
    t.replace("request via https://github.com/PlotJuggler/PlotJuggler/issues.",
              f"request via {ISSUES} (this build is made by CSS Electronics,\nnot by the PlotJuggler project).")
    t.replace("; also at https://github.com/PlotJuggler/PlotJuggler\n",
              f": PlotJuggler commit {p['plotjuggler_commit']}\n"
              f"    ({p['plotjuggler']}) with the build changes of web/build.py in plotjuggler-cansub\n"
              "\n"
              f"  {archive_name}\n"
              f"    CANsub stream plugin {p['plugin_version']} and CSV loader {p['csv_loader_version']}: `git archive` of\n"
              f"    plotjuggler-cansub revision {revision},\n"
              f"    whose {'/ and '.join(PLUGIN_DIRS)}/ are copied into pj_official_plugins below;\n"
              f"    also at {REPO_URL}/tree/{revision}\n")
    t.save()


def package(work, src, env, node, p):
    deploy = work / "deploy"
    run([node, "scripts/package_wasm.mjs", "--source", work / "build" / "pj_app", "--output", deploy], cwd=src, env=env)
    sources = deploy / "sources"
    run([node, "scripts/wasm_source_offer.mjs", "--links", "--output", sources], cwd=src, env=env)
    if repo_dirty():
        print("WARNING: uncommitted changes in plotjuggler-cansub: the archive below is HEAD, not what was built. "
              "Commit, rebuild from prepare, then deploy.")
    revision = repo_revision()
    archive = f"plotjuggler-cansub-{revision[:12]}.tar.gz"
    run(["git", "-C", REPO, "archive", "--format=tar.gz", f"--prefix=plotjuggler-cansub-{revision[:12]}/",
         "-o", sources / archive, revision])
    fix_source_offer(sources / "SOURCE-OFFER.txt", src, p, archive, revision)
    shutil.copyfile(WEB / "htaccess", deploy / ".htaccess")
    info = {"built": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%MZ"), "plugin_version": p["plugin_version"],
            "csv_loader_version": p["csv_loader_version"], "plotjuggler_cansub": revision, "plotjuggler": p["plotjuggler_commit"],
            "plotjuggler_patched": out(["git", "-C", src, "rev-parse", "HEAD"]),
            "pj_official_plugins": f"{p['plugins']}@{p['plugins_commit']}", "c_cpp_sdk_cansub": p["sdk_url"],
            "qt": p["qt"]}
    (sources / "cansub-build.json").write_text(json.dumps(info, indent=2) + "\n")
    print(json.dumps(info, indent=2))
    print("deploy package:", deploy)


# ---------------------------------------------------------------- main

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--work", default="C:/tmp/pjw-cansub")
    ap.add_argument("--qt", default="C:/tmp/pjw-qt/6.12.0", help="aqt output dir with wasm_multithread and a host kit")
    ap.add_argument("--host-kit", default="msvc2022_64")
    ap.add_argument("--emsdk", default=os.environ.get("EMSDK", "C:/Users/marti/tools/emsdk"))
    ap.add_argument("--path", help="extra PATH entries (cmake 3.x, ninja), os.pathsep-separated; default $PJW_PATH")
    ap.add_argument("--jobs", type=int, default=8)
    ap.add_argument("--from", dest="start", choices=STEPS, default="prepare")
    a = ap.parse_args()

    work = Path(a.work)
    work.mkdir(parents=True, exist_ok=True)
    src, build = work / "PlotJuggler", work / "build"
    p = read_pins()
    print(json.dumps(p, indent=2))
    env, node = toolchain_env(a)
    todo = STEPS[STEPS.index(a.start):]

    if "prepare" in todo:
        if repo_dirty():
            print("WARNING: uncommitted changes in the plugins, cmake/ or web/ are built in, "
                  "but the source archive is made from HEAD")
        plugins_sha = prepare_plugins(work, p)
        checkout_plotjuggler(src, p)
        upstream = re.search(r"pj-official-plugins/tar\.gz/([0-9a-f]{40})",
                             (src / "cmake" / "PjWasmDependencies.cmake").read_text()).group(1)
        compare_plugin_pins(upstream, p)
        patch_plotjuggler(src, p, plugins_sha)

    if "configure" in todo:
        qt = Path(a.qt)
        run([tool(env, "embuilder"), "build", "zlib"], env=env)   # MF4/BLF loaders: find_package(ZLIB) in the sysroot
        run([tool(env, "cmake"), "-S", src, "-B", build, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
             f"-DCMAKE_TOOLCHAIN_FILE={qt.as_posix()}/wasm_multithread/lib/cmake/Qt6/qt.toolchain.cmake",
             f"-DQT_CHAINLOAD_TOOLCHAIN_FILE={Path(a.emsdk).as_posix()}/upstream/emscripten/cmake/Modules/Platform/"
             "Emscripten.cmake",
             f"-DQT_HOST_PATH={qt.as_posix()}/{a.host_kit}",
             f"-DFETCHCONTENT_SOURCE_DIR_PJ_OFFICIAL_PLUGINS={(work / 'pj_official_plugins').as_posix()}",
             "-DPJ_WASM_WITH_SCENE2D=OFF", "-DPJ_WASM_WITH_VIDEO=OFF", "-DPJ_WASM_WITH_PYTHON=OFF",
             "-DPJ_BUILD_TESTS=OFF", "-DPJ_BUILD_DEMOS=OFF", "-DBUILD_TESTING=OFF"], env=env)

    if "build" in todo:
        run([tool(env, "cmake"), "--build", build, "--target", "pj_app", "--parallel", a.jobs], env=env)

    if "package" in todo:
        package(work, src, env, node, p)


if __name__ == "__main__":
    main()
