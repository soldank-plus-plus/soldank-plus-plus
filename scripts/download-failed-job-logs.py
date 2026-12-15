#!/usr/bin/env python3
"""Download raw logs for failed jobs in a GitHub Actions run."""

import argparse
from contextlib import contextmanager
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
from urllib.error import HTTPError
from urllib.parse import urlsplit
from urllib.request import Request, urlopen


def github_token(username=None, env=None):
    env = os.environ if env is None else env
    token = env.get("GH_TOKEN") or env.get("GITHUB_TOKEN")
    if token and not username:
        return token, None
    if not shutil.which("gh"):
        return None, "GitHub CLI (gh) was not found on PATH."

    command = ["gh", "auth", "token", "--hostname", "github.com"]
    if username:
        command.extend(["--user", username])
        env = env.copy()
        env.pop("GH_TOKEN", None)
        env.pop("GITHUB_TOKEN", None)
    result = subprocess.run(
        command,
        capture_output=True,
        text=True,
        check=False,
        env=env,
    )
    token = result.stdout.strip()
    if result.returncode == 0 and token:
        return token, None
    account = f" for {username}" if username else ""
    return None, (
        f"GitHub CLI could not retrieve a token{account}. "
        "Check 'gh auth status --hostname github.com'."
    )


@contextmanager
def temporary_github_login():
    print("Please log in to your GitHub account first.", flush=True)
    with tempfile.TemporaryDirectory(prefix="github-log-auth-") as directory:
        env = os.environ.copy()
        env.update(
            GH_CONFIG_DIR=directory,
            GIT_CONFIG_GLOBAL=str(Path(directory) / "gitconfig"),
            GIT_CONFIG_NOSYSTEM="1",
        )
        command = ["gh", "auth"]
        login = subprocess.run(
            [*command, "login", "--hostname", "github.com", "--web", "--expiring",
             "--git-protocol", "https", "--insecure-storage"],
            env=env,
            cwd=directory,
            check=False,
        )
        if login.returncode:
            raise RuntimeError("GitHub CLI login failed.")
        try:
            token, error = github_token(env=env)
            if error:
                raise RuntimeError(error)
            yield token
        finally:
            logout = subprocess.run(
                [*command, "logout", "--hostname", "github.com"],
                env=env,
                cwd=directory,
                check=False,
            )
            if logout.returncode:
                print("GitHub CLI logout failed. The temporary configuration will be removed.",
                      file=sys.stderr)


def open_github_api(path, token):
    request = Request(f"https://api.github.com/{path}")
    request.add_header("Accept", "application/vnd.github+json")
    if token:
        # GitHub redirects log downloads to a signed URL on another host.
        request.add_unredirected_header("Authorization", f"Bearer {token}")
    return urlopen(request, timeout=60)


def failed_jobs(run_path, token):
    page = 1
    while True:
        with open_github_api(f"{run_path}/jobs?per_page=100&page={page}", token) as response:
            jobs = json.load(response)["jobs"]

        for job in jobs:
            if job["conclusion"] == "failure":
                yield job
        if len(jobs) < 100:
            return
        page += 1


def download_log(repo_path, job_id, destination, token):
    temp_path = None
    try:
        with open_github_api(f"{repo_path}/actions/jobs/{job_id}/logs", token) as response:
            with tempfile.NamedTemporaryFile(dir=".", prefix=".job-log-", delete=False) as output:
                temp_path = Path(output.name)
                shutil.copyfileobj(response, output)
        temp_path.replace(destination)
    finally:
        if temp_path is not None:
            temp_path.unlink(missing_ok=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--user", help="use this saved GitHub CLI account")
    parser.add_argument("url", help="GitHub Actions workflow run URL (or a job URL within it)")
    args = parser.parse_args()
    url = urlsplit(args.url)
    match = re.fullmatch(
        r"/([\w-]+/[\w.-]+)/actions/runs/([0-9]+)"
        r"(?:/attempts/([0-9]+))?(?:/job/[0-9]+)?/?",
        url.path,
        flags=re.ASCII,
    )
    if url.scheme != "https" or url.netloc != "github.com" or not match:
        parser.error("expected a URL such as https://github.com/OWNER/REPO/actions/runs/RUN_ID")

    repository, run_id, attempt = match.groups()
    repo_path = f"repos/{repository}"
    run_path = f"{repo_path}/actions/runs/{run_id}"
    if attempt:
        run_path = f"{run_path}/attempts/{attempt}"
    try:
        token, auth_error = github_token(args.user)
        if token:
            with open_github_api("user", token) as response:
                username = json.load(response)["login"]
            answer = input(f"You're logged in as {username}. Do you wish to continue? (Y/n) ")
            if answer.strip().lower() not in ("", "y", "yes"):
                return 0
            return save_failed_logs(repo_path, run_path, run_id, repository, token)
        if args.user or not shutil.which("gh"):
            raise RuntimeError(auth_error)
        with temporary_github_login() as token:
            return save_failed_logs(repo_path, run_path, run_id, repository, token)
    except (OSError, EOFError, ValueError, KeyError, RuntimeError) as error:
        print(f"Could not authenticate with GitHub: {error}", file=sys.stderr)
        return 1


def save_failed_logs(repo_path, run_path, run_id, repository, token):
    try:
        jobs = list(failed_jobs(run_path, token))
    except (OSError, ValueError, KeyError) as error:
        print(f"Could not list jobs for run {run_id}: {error}", file=sys.stderr)
        return 1

    if not jobs:
        print(f"No failed jobs found for run {run_id}.")
        return 0

    exit_code = 0
    for job in jobs:
        job_id = job["id"]
        name = re.sub(r"[^a-zA-Z0-9_-]+", "-", job["name"]).strip("-")[:100] or "job"
        destination = Path(f"github-run-{run_id}-{job_id}-{name}.log")
        try:
            download_log(repo_path, job_id, destination, token)
            print(f"Saved {destination}")
        except HTTPError as error:
            if error.code == 403 and urlsplit(error.geturl()).hostname == "api.github.com":
                print(
                    f"GitHub refused access to logs for job {job_id}. "
                    f"Check that your credentials have Actions read access to {repository}.",
                    file=sys.stderr,
                )
            else:
                print(f"Could not download job {job_id} ({job['name']}): {error}", file=sys.stderr)
            exit_code = 1
        except OSError as error:
            print(f"Could not download job {job_id} ({job['name']}): {error}", file=sys.stderr)
            exit_code = 1

    return exit_code


if __name__ == "__main__":
    sys.exit(main())
