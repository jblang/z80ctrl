"""Select CI tasks and locate unchanged build products on the trusted branch."""

from functools import cache
import argparse
import json
import os
import subprocess

from changes import changed_paths, classify_paths, OUTPUTS


ARTIFACTS = {
    "firmware": "firmware",
    "guest": "guest",
    "romwbw": "romwbw",
    "package": "z80ctrl-rev6.zip",
    "docs": "documentation",
}
COMPONENTS = ("firmware", "guest", "romwbw")


def native_jobs(changed):
    for runner, env in (("windows-latest", "host-win"), ("macos-latest", "host")):
        for task in ("firmware", "checks", "guest", "integration", "romwbw"):
            if env == "host" and task == "firmware":
                continue
            key = "native_romwbw" if task == "romwbw" else task
            selected = changed["native"] or changed[key]
            if env == "host-win":
                selected |= changed["win_tools"] and task in {"guest", "integration", "romwbw"}
                selected |= changed["win_launcher"] and task == "romwbw"
            if selected:
                # RomWBW's Unix Makefiles expand absolute paths without quoting them.
                checkout = "z80ctrl" if env == "host" and task == "romwbw" else "z80ctrl checkout"
                yield {"task": task, "os": runner, "env": env, "checkout": checkout}


def select_native(runner="all", task="all"):
    jobs = native_jobs(dict.fromkeys(OUTPUTS, True))
    return [job for job in jobs
            if (runner in ("", "all") or job["os"] == runner)
            and (task in ("", "all") or job["task"] == task)]


def select(changed, push, find):
    """Work backwards from requested checks and the two pieces of a Pages deployment."""
    publish = push and (changed["docs"] or changed["package"])
    tasks = dict(changed, publish=publish, reuse={})

    def require(product):
        if not tasks[product]:
            run = find(product)
            if run:
                tasks["reuse"][product] = run
            else:
                tasks[product] = True

    if publish:
        require("docs")
    if publish or tasks["test_package"]:
        require("package")
    if tasks["package"]:
        tasks["test_package"] = True
        for product in COMPONENTS:
            require(product)
    # Recovering missing Linux artifacts must not schedule extra native checks.
    tasks["hosts"] = list(native_jobs(changed))
    tasks["native"] = bool(tasks["hosts"])
    tasks["components"] = [key for key in COMPONENTS if tasks[key]]
    return tasks


def api(path):
    return json.loads(subprocess.check_output(
        ["gh", "api", f"repos/{os.environ['GITHUB_REPOSITORY']}/actions/{path}"]))


@cache
def changes_since(sha):
    # A force push can make a successful run's commit unreachable.
    if not sha or subprocess.run(["git", "cat-file", "-e", sha], stderr=subprocess.DEVNULL).returncode:
        return dict.fromkeys(OUTPUTS, True)
    return classify_paths(changed_paths(sha))


def resolve(push, number):
    # A failed or superseded push must not become the baseline for the next push.
    history = api("workflows/ci.yml/runs?event=push&branch=master&status=success&per_page=100")
    runs = {run["id"]: run["head_sha"] for run in history["workflow_runs"]
            if run["run_number"] < number}
    base = next(iter(runs.values()), None)
    print(f"Comparing HEAD with {base or 'no previous successful push'}")
    changed = changes_since(base)

    def find(product):
        # Artifacts with the same name may also exist on PRs and failed runs.
        # Check the producing revision too, in case a newer artifact was deleted.
        listing = api(f"artifacts?name={ARTIFACTS[product]}&per_page=100")
        for artifact in listing["artifacts"]:
            run = (artifact.get("workflow_run") or {}).get("id")
            if run in runs and not artifact["expired"] and not changes_since(runs[run])[product]:
                return run
        return None

    return select(changed, push, find)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--native", action="store_true",
                        help="select cross-platform jobs for a manual workflow run")
    parser.add_argument("--os", default="all",
                        help="runner filter for --native (default: all)")
    parser.add_argument("--task", default="all",
                        help="task filter for --native (default: all)")
    args = parser.parse_args(argv)
    if args.native:
        jobs = select_native(args.os, args.task)
        print(json.dumps(jobs, indent=2))
        with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as output:
            print("jobs=" + json.dumps(jobs), file=output)
        return
    tasks = resolve(os.environ["GITHUB_EVENT_NAME"] == "push", int(os.environ["GITHUB_RUN_NUMBER"]))
    print(json.dumps(tasks, indent=2))
    with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as output:
        print("tasks=" + json.dumps(tasks), file=output)


if __name__ == "__main__":
    main()
