# Hierarchical local-reset verification

After initial qualification, Codex and Pi may generate or run the `hour`
case only when the user explicitly requests verification of all cases.
Pass `--all-cases` after each `run_local_reset_scale.py` subcommand for
that case. Keep it out of routine checks and the four-example campaign.

`summarize --all-cases` covers `hundreds`, `thousands`, `ten_thousands`,
`d05`, `d20`, `d39`, `wide` and `hour`. Leave the retired
`hundred_thousands` and `millions` cases out of this campaign.
