# AppSumo

Status: **Business decision needed.**

AppSumo sells lifetime-deal codes, usually for SaaS. It does not host downloads. To sell there, CamAwesome needs something a code unlocks: a license-key check, a paid feature tier, cloud services, or priority support. An open-source app that is free on GitHub has none of these today.

Options, if wanted:

1. Sell a supporter bundle (Steam or Store key plus perks) as the deal. No code changes.
2. Add a license-key system for paid-only features. The code is GPL-3.0-or-later, so paid features would be public source too; anyone may build them without a key. Closed paid features are possible only under the CLA's relicensing grant and need a separate decision.

Secrets (if pursued): partner account and code lists in `distribution/secrets/appsumo.env`. Code lists are never committed.
