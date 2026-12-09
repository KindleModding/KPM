# KPM
Kindle Package Manager

# Commands
## add-repo
`kpm add-repo <repo>`

This adds a repository to KPM.  
The repository can either be a URL or a string in the following format which resolves to a URL:
### Repo Providers
- `gh` - raw github repository, in the format `gh/username/repo/path` where:
  - `path` is optional and may contain one or more `/`, if present, must point to the json manifest file, must not contain the `.json` extension
  - `path` defaults to `manifest`
  - resolves to `https://raw.githubusercontent.com/username/repo/HEAD/path.json`
- `ghio` - github pages repository, in the format `ghio/username/path/manifest_name` where:
  - `path` is optional and may contain one or more `/`, if present, must point to the json manifest file, must not contain the `.json` extension
  - `path` defaults to `manifest`
  - resolves to `https://username.github.io/path.json`

#### Special cases:
- `gh/username` resolves to `username.github.io/manifest.json`