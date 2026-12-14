# Restoring the original Git history

The course ZIP contains the complete bundle in one file. For this GitHub copy, run these commands from the repository root in Git Bash or Linux to reassemble the seven parts and review prior releases.

```sh
cat evidence/history/part-0[0-6] > evidence/release3_history.bundle
git hash-object evidence/release3_history.bundle
git bundle verify evidence/release3_history.bundle
git clone -b main evidence/release3_history.bundle ../restored_release3
git -C ../restored_release3 log --oneline
```

Expected Git blob hash for the assembled file is `c8a3924b6ae75e05122d06e04cb312915a9be96a`. The restored main branch ends at `e634903cf08a339165ba12d2234c79aea9bcd9df`.
