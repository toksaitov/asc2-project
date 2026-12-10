"""Verify and publish the exact archives checked by the SDK workflow."""

import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import time
import tarfile
import zipfile
from urllib.parse import quote

HOSTS = [f"{s}-{a}" for s in ("linux", "macos", "windows") for a in ("x86_64", "arm64")]


def gh(*args):
    return subprocess.check_output(["gh", *args], text=True).strip()


def digest(path):
    with path.open("rb") as file:
        return hashlib.file_digest(file, "sha256").hexdigest()


def verify_platform(repo, sha):
    for _ in range(120):
        runs = json.loads(gh("run", "list", "-R", repo, "--workflow", "test.yaml", "--commit", sha,
                             "--event", "push", "--json", "headSha,status,conclusion,databaseId"))
        exact = [run for run in runs if run["headSha"] == sha]
        if any(run["conclusion"] == "success" for run in exact):
            return
        if exact and all(run["status"] == "completed" for run in exact):
            raise ValueError(f"Platform workflow failed for {sha}")
        time.sleep(15)
    raise RuntimeError(f"No passing platform workflow for {sha}")


def publish(repo, tag, sha, title, body, assets, latest, prerelease=False):
    # Resolve both lightweight and annotated tags. A retry may see a draft
    # before GitHub has created its tag, or an already published release.
    ref = subprocess.run(["git", "ls-remote", "--tags", "origin", "refs/tags/" + tag,
                          "refs/tags/" + tag + "^{}"], capture_output=True, text=True, check=True)
    if ref.stdout and ref.stdout.splitlines()[-1].split()[0] != sha:
        raise ValueError(f"Tag {tag} belongs to a different commit")
    info = subprocess.run(["gh", "release", "view", tag, "-R", repo, "--json",
                           "isDraft,targetCommitish,assets"], capture_output=True, text=True)
    draft = True
    if info.returncode == 0:
        release = json.loads(info.stdout)
        draft = release["isDraft"]
        if not ref.stdout and release["targetCommitish"] != sha:
            raise ValueError(f"Release {tag} belongs to a different commit")
        if set(a["name"] for a in release["assets"]) - set(assets):
            raise ValueError(f"Unexpected assets on {tag}")
    else:
        gh("release", "create", tag, "-R", repo, "--draft", "--target", sha, "--title", title,
           "--notes-file", body, "--latest=false", *(["--prerelease"] if prerelease else []))
    if draft:
        for path in assets.values():
            gh("release", "upload", tag, "-R", repo, path, "--clobber")
    with tempfile.TemporaryDirectory(dir=body.parent) as tmp:
        names = json.loads(gh("release", "view", tag, "-R", repo, "--json", "assets"))
        if {a["name"] for a in names["assets"]} != set(assets):
            raise ValueError(f"The assets on {tag} differ")
        for name, original in assets.items():
            dest = Path(tmp) / name
            gh("release", "download", tag, "-R", repo, "--pattern", name, "--dir", tmp)
            if digest(dest) != digest(original):
                raise ValueError(f"Downloaded {name} differs")
            dest.unlink()
    if draft:
        gh("release", "edit", tag, "-R", repo, "--draft=false", "--notes-file", body,
           "--latest=" + str(latest).lower())


def sums(assets, folder):
    out = folder / "SHA256SUMS"
    out.write_text("".join(f"{digest(p)}  {name}\n" for name, p in sorted(assets.items())))
    return {**assets, out.name: out}


def main(root, version, sha, ref):
    repo = os.environ["GITHUB_REPOSITORY"]
    if ref == "refs/heads/main":
        tag = "sdk-" + version
    elif re.fullmatch("refs/tags/sdk-pre-[0-9]+", ref):
        tag = ref.split("/")[-1]
    else:
        raise ValueError("A release requires main or a prerelease tag")
    source_tag = "sdk-sources-" + version
    downloads = []
    packages = {}
    for host in HOSTS:
        name = f"asc2-sdk-{version}-{host}." + ("zip" if host.startswith("windows-") else "tar.xz")
        path = root / ("sdk-" + host) / name
        if not path.is_file() or not path.stat().st_size:
            raise FileNotFoundError(path)
        packages[name] = path
        downloads.append(f"https://github.com/{repo}/releases/download/{tag}/{quote(name)}")
    sources = {}
    for p in sorted(root.glob("sources-*/*")):
        if p.name in sources and digest(sources[p.name]) != digest(p):
            raise ValueError(f"Conflicting source files: {p.name}")
        sources[p.name] = p
    if not sources or not any(p.startswith("platform-") for p in sources):
        raise ValueError("Missing corresponding source")
    emulated_gcc = False
    source_hashes = {name: digest(p) for name, p in sources.items()}
    for archive in packages.values():
        manifest = "asc2-sdk/licenses/sources.sha256"
        if archive.suffix == ".zip":
            with zipfile.ZipFile(archive) as package:
                sums_text = package.read(manifest).decode()
                if archive.name.endswith("-windows-arm64.zip"):
                    emulated_gcc = "asc2-sdk/licenses/gcc-host" in package.namelist()
        else:
            with tarfile.open(archive, "r|xz") as package:
                for item in package:
                    if item.name == manifest:
                        sums_text = package.extractfile(item).read().decode()
                        break
                else:
                    raise ValueError(f"{archive.name} lacks {manifest}")
        if not sums_text.strip():
            raise ValueError(f"{archive.name} lists no sources")
        for line in sums_text.splitlines():
            checksum, name = line.split("  ", 1)
            if source_hashes.get(name) != checksum:
                raise ValueError(f"{archive.name} lacks matching source {name}")
    verify_platform(repo, sha)
    with tempfile.TemporaryDirectory(dir=root) as temp:
        stage = Path(temp)
        notes = stage / "notes.md"
        notes.write_text("Source archives used to build ASC2 SDK " + version + " at `" + sha + "`.\n")
        publish(repo, source_tag, sha, "Sources for ASC2 SDK " + version, notes,
                sums(sources, stage), False, True)
        body = Path(__file__).with_name("Release.md").read_text()
        if emulated_gcc:
            body = body.replace("picotool run as x86-64 programs.", "picotool run as x86-64 programs. GCC in this Arm package also runs under Windows x86-64 emulation.")
        for host, url in zip(HOSTS, downloads, strict=True):
            suffix = host + (".zip" if host.startswith("windows-") else ".tar.xz")
            label = "`" + suffix + "`"
            if body.count(label) != 1:
                raise ValueError(f"Release table lacks a unique row for {host}")
            body = body.replace(label, "[" + suffix + "](" + url + ")")
        notes.write_text(body.replace("The corresponding sources are available with this release.", f"[Download the corresponding sources](https://github.com/{repo}/releases/tag/{source_tag})."))
        stable = ref == "refs/heads/main"
        publish(repo, tag, sha, "ASC2 SDK " + version, notes, sums(packages, stage), stable, not stable)
        print(f"Verified and published {tag} at {sha} with six packages")


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve(), *sys.argv[2:])
