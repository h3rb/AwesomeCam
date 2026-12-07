# CLA Assistant setup

One-time setup by a repository admin (Friend). Uses the hosted [CLA Assistant](https://cla-assistant.io), a free service by SAP: contributors click through once, their GitHub account and timestamp are recorded, and a `license/cla` status check blocks unsigned PRs.

`CLA.md` in this repo is the canonical text. The gist below is the copy CLA Assistant shows.

## Steps

1. **Create the gist.** At https://gist.github.com, signed in as `h3rb`: filename `AwesomeCam-CLA.md`, contents of `CLA.md`, **public** gist (CLA Assistant cannot read secret gists reliably). Optional second file named `metadata` to collect fields:

   ```json
   {
     "name": { "title": "Full legal name", "type": "string", "githubKey": "name", "required": true },
     "email": { "title": "Email", "type": "string", "githubKey": "email", "required": true },
     "agreement": { "title": "I am signing on behalf of myself, or my employer has authorized this", "type": "boolean", "required": true }
   }
   ```

2. **Link the repo.** Open https://cla-assistant.io, sign in with GitHub, grant the requested access (it needs repo webhook and status permissions). Choose **Configure CLA**, pick repository `h3rb/AwesomeCam` and the gist, then **Link**.
3. **Allowlist** bots and the owner: in the repo's CLA settings add `h3rb,dependabot[bot],github-actions[bot]`. Commits by Entergalactic LC's own staff are covered by employment or contract, not the CLA.
4. **Require the check.** GitHub → repo Settings → Branches (or Rulesets) → rule for `main` → require status check `license/cla` along with the CI checks.
5. **Test.** Open a PR from a second account or ask a tester. The bot should comment with a signing link and the check should go green after signing.

## Changing the CLA

1. Edit `CLA.md`, bump its version line, record why in a decision note.
2. Update the gist with the same text. CLA Assistant then asks everyone to re-sign on their next PR.

## Records

Export signatures from cla-assistant.io (**Export** on the repo's CLA page, CSV) before each release and keep them with Entergalactic LC's company records, not in this repository.

## Before paid editions launch

Have a lawyer review `CLA.md`, specifically the relicensing grant (section 3), the open-source promise (section 7) and governing law. It is a draft written without legal review.
