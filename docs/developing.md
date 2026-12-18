# Develop WriterTool locally

WriterTool is the repository for WriterOS. Use one Git checkout as your working copy. If you build on Windows, keep that checkout on Ubuntu’s WSL filesystem, for example under `~/src/WriterTool`. Keep personal manuscripts, disk images, and build output outside commits.

## Start a change

After the repository is published, copy its HTTPS address from the GitHub **Code** menu. Clone it once from a Linux or Ubuntu WSL terminal:

```sh
mkdir -p ~/src
cd ~/src
git clone <repository-URL>
cd WriterTool
```

For each new change, start from the latest `main` and create a branch:

```sh
git switch main
git pull --ff-only
git switch -c fix/example
```

Open that working copy in your editor or in Codex. Make the change and run `sh scripts/test-host.sh --ui`. After an initial system build, use `sh scripts/build.sh --app-only` for a compiler check or `sh scripts/build.sh --app` for an image to test in QEMU. [Build guide](building.md)

## Update GitHub

Check the changes before recording and uploading them:

```sh
git status
git diff
git add path/to/changed-file
git commit -m "Describe the change"
git push -u origin fix/example
```

Replace the example path and branch with the ones you used. Open a pull request on GitHub so you can review the changes and test results before merging into `main`. After merging, run `git switch main` and `git pull --ff-only` in your local checkout again. [GitHub flow](https://docs.github.com/en/get-started/using-github/github-flow)

Codex can edit the working copy, run tests, and help prepare a commit or pull request. A local edit or commit stays local until someone pushes it. Ask Codex explicitly when you want it to push or open a pull request. Publishing a downloadable WriterOS image is a separate step. [Release process](release-process.md)
