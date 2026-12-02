# Secrets templates

Copy a file to `../secrets/` without the `.example` suffix and fill it in. `../secrets/` is gitignored; check with:

```powershell
git check-ignore -v distribution/secrets/steam.env
```

CI uses repository secrets with the same variable names.
