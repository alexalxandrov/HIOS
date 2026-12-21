# seL4 proof runner (X64)

## Why this runner profile exists

Run #27 completed the host setup, Isabelle initialization, parser generation and X64 CSpec build, then lost communication with the standard hosted runner while the formal proof was active. Its successful `CKernel` regression record reported **14.64 GiB peak process-tree PSS** on a machine with about **14.75 GiB initially available RAM**. This is too close to the host limit for the later CSpec and CBaseRefine work.

The proof workflow therefore requires a dedicated x86_64 Linux runner with this minimum visible capacity:

- 64 GB RAM class (the workflow checks at least 58 GiB total and 54 GiB available).
- At least 16 logical CPU threads.
- At least 80 GiB free on the filesystem containing `RUNNER_TEMP`; a 150 GB or larger SSD volume is recommended.
- Ubuntu 24.04 LTS x86_64.
- Non-interactive access to the installed host tools. The workflow no longer uses `sudo` to install packages while a proof is running.

The proof job wall timeout is **21 hours**, not five hours. The invocation also passes `--scale-timeouts 2.0` to the pinned l4v regression runner: its `CBaseRefine` CPU timeout rises from 8 to **16 CPU-hours**, and `CRefine` from 10 to **20 CPU-hours**. These are CPU-time budgets, not promised wall-clock durations. GitHub permits self-hosted jobs to run up to five days; the 21-hour workflow timeout remains below the 24-hour `GITHUB_TOKEN` lifetime caveat. A standard or larger GitHub-hosted runner remains subject to the six-hour hosted-job ceiling.

## Security model

HIOS is a public repository. GitHub warns that persistent self-hosted runners are generally unsafe for public repositories because untrusted workflow code can compromise the runner.

This workflow is deliberately restricted:
- The proof job runs only on `workflow_dispatch` from `refs/heads/main`.
- Pull requests execute only the hosted `workflow-lint` job; they never schedule the self-hosted proof runner.
- The proof runner uses a custom label, `hios-proof-64gb`, in addition to the standard `self-hosted`, `linux`, and `x64` labels.
- Register it as an **ephemeral** runner (`--ephemeral`) on a disposable VM dedicated to this repository. Do not use a personal workstation or a machine containing credentials, SSH keys, production data, or access to a private LAN.
- After the proof job, discard/reimage the VM and its workspace. For the later `crefine` dispatch, register another fresh ephemeral VM; the CBaseRefine heap is restored through the GitHub Actions cache.

These controls reduce the attack surface but do not make a persistent self-hosted runner suitable for untrusted pull-request code. Do not remove the branch/event condition or route PR jobs to this runner.

## Provision host dependencies

On a fresh Ubuntu 24.04 x86_64 VM, check out the trusted `main` branch and provision the packages as an administrator:

```bash
git clone https://github.com/alexalxandrov/HIOS.git
cd HIOS
git checkout main
sudo bash tools/provision-sel4-proof-host.sh
```

The provisioning script installs the native build tools, Python, Stack/MLton, TeX Live and seL4/l4v host utilities used by the workflow. It does not install Docker and does not configure the GitHub runner. The workflow verifies these dependencies before starting any proof work.

## Register the ephemeral GitHub runner

1. Open **HIOS → Settings → Actions → Runners → New self-hosted runner**.
2. Choose **Linux / x64** and copy the current download and extraction commands from GitHub. Do not reuse an old runner archive URL or registration token.
3. In the generated `config.sh` command, add the custom label and ephemeral mode:

   ```bash
   ./config.sh --url https://github.com/alexalxandrov/HIOS --token '<ONE_TIME_TOKEN_FROM_GITHUB_UI>' --labels hios-proof-64gb --ephemeral --unattended
   ```

   The placeholder is not a real token. Use the one-time token displayed in the GitHub UI; never commit it, place it in a workflow, or send it in chat.
4. Start the runner with `./run.sh` and keep the VM running while the job is queued and executing. The runner will unregister itself after one job because it is ephemeral.

Use a runner group restricted to the HIOS repository if the account offers that control. The runner account should be dedicated and should not hold any user secrets.

## Launch the formal proof

After GitHub shows the runner as **Idle** with labels `self-hosted`, `linux`, `x64`, and `hios-proof-64gb`:

1. Open **Actions → seL4 17.0.0 X64 CRefine proof run → Run workflow**.
2. Select branch `main`.
3. Select stage `cbase` for the first attempt.

The job fails before Isabelle starts if the runner does not meet the RAM, CPU or free-disk gate. It will not silently fall back to a 16-GiB GitHub-hosted runner.

Only after `cbase` succeeds and the `CBaseRefine` heap checkpoint is saved and hash-verified should a new ephemeral runner be registered for a separate manual `crefine` dispatch.

## Operational notes

- Keep the pinned seL4, l4v, Isabelle and X64 configuration unchanged.
- Do not add Docker; it is not used or required.
- Retain the runner's local `_diag` logs and host journal until the job has been reviewed. This is especially important if the runner itself loses communication.
- The workflow prints per-minute telemetry: CPU/RAM, disk, CPU/memory/I/O PSI, cgroup memory and CPU counters, and the highest-RSS processes.
- The proof stage's l4v regression timeout and the workflow job timeout are separate limits. The workflow sets `--scale-timeouts 2.0`, giving `CBaseRefine` 16 CPU-hours and `CRefine` 20 CPU-hours, and sets a 21-hour wall timeout for the job. The workflow timeout must remain below the 24-hour token lifetime caveat so post-job cache/artifact operations can complete.
