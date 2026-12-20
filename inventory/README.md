# Target hardware inventory

The initial target is the owner's HP x86_64 machine, currently running Kali Linux.

## Collect

From the HIOS repository root, run:

```bash
bash tools/collect-hardware.sh
```

The collector is read-only with respect to the system. It does not install packages, load kernel modules, write firmware, change boot settings, mount devices, or require root. Its only write is the Markdown report.

Default output:

```
inventory/hardware-report.md
```

You may choose another output path:

```bash
bash tools/collect-hardware.sh /tmp/hios-hardware-report.md
```

## What it records

- OS release, kernel, architecture, and boot mode;
- CPU model, topology, and supported features exposed by `lscpu`;
- RAM summary;
- DMI system, motherboard, and firmware model/version fields (not serial numbers);
- PCI devices and bound kernel driver/module names;
- USB device vendor/product IDs and descriptions;
- storage device model, size, transport, rotational/removable flags, and filesystem type;
- Secure Boot state if `mokutil` is already installed;
- TPM presence/version when exposed by sysfs;
- IOMMU availability and group count;
- graphics renderer if `glxinfo` is already installed.

Missing optional tools are reported as unavailable. The script does not install them.

## Privacy review before publishing

The collector intentionally omits serial numbers, UUIDs, MAC addresses, IP addresses, usernames, hostnames, mounted paths, and full kernel logs. Hardware model and PCI/USB IDs can still fingerprint a machine, so review the report before committing it to a public repository.

Do not add unredacted output from `dmidecode`, `lshw`, `ip addr`, `ifconfig`, or full `dmesg` unless it has been reviewed and sanitized.

## Why the inventory matters

The exact device IDs determine whether a boot path, storage driver, GPU path, Wi-Fi driver, USB host controller, audio driver, TPM, IOMMU, and Secure Boot design are feasible. Do not select a target driver based only on the HP brand or a guessed model.


## Commit only after review

The generated report is ignored by Git by default to prevent accidental disclosure. After inspecting it and deciding that the hardware fingerprint is acceptable for a public repository, add it explicitly:

```bash
git add -f inventory/hardware-report.md
git commit -m "Add reviewed target hardware inventory"
git push
```

If you do not want to publish the report, keep it local and share only selected fields or a redacted copy.

## Development toolchain inventory

Before building L4Re/Fiasco or seL4, collect the installed tools and target CPU features without changing the Kali host:

~~~bash
bash tools/collect-dev-environment.sh
~~~

Default output:

~~~text
inventory/dev-environment-report.md
~~~

The file is ignored by Git. The collector does not install packages, run builds, use root, change firmware/EFI/TPM, or write to disks beyond its own report. It records the CPU flags needed by the Microkit x86_64 generic configuration, available compiler/build/emulator tools, RAM and free space on the filesystem containing the HIOS checkout. It deliberately omits hostname, username, serials, UUIDs, network addresses and full filesystem paths. Review before sharing.


## Recording exact source revisions

After a multi-repository source workspace has been synchronized, record every repository SHA before building:

~~~bash
bash tools/record-source-lock.sh "$HOME/hios-candidate-l"
~~~

The script writes HIOS-source-lock.md in the workspace root with mode 0600. It records relative repository paths, sanitized origin URLs, full commit SHAs, branches and clean/dirty status. It does not fetch, checkout, reset or modify source repositories. Keep the lock local until all remote URLs and paths have been reviewed.
