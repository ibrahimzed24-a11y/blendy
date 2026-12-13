# Vendored agent skills

These are the open-source skill repositories Ibrahim asked us to adopt engineering discipline from. They are vendored here, not linked, so any agent working in this repository reads them before it builds.

Read this index first, then the entry file of the skill that matches the work. Copy only markdown was vendored: entry files plus the reference files they point at. Images, binaries, sites and examples were left out. The whole tree is capped at about 2 MB.

| Source repo | What it covers | Entry file |
| --- | --- | --- |
| `obra/superpowers` | Planning and disciplined execution habits for coding agents: brainstorming, writing plans, executing plans in small verified steps. | `skills/obra_superpowers/AGENTS.md` |
| `addyosmani/agent-skills` | Agent skill patterns from Addy Osmani: how to write skills an agent will actually follow, plus adoption guides. | `skills/addyosmani_agent-skills/AGENTS.md` |
| `mattpocock/skills` | TypeScript-first engineering skills: types, testing, refactoring discipline, how to scope work. | `skills/mattpocock_skills/AGENTS.md` |
| `OthmanAdi/planning-with-files` | File-based planning: keep the plan in PLAN.md on disk so work survives context loss, with milestones and progress tracking. | `skills/OthmanAdi_planning-with-files/AGENTS.md` |
| `garrytan/gstack` | Shipping discipline: test value bar, browser internals, release and support process for shipped software. | `skills/garrytan_gstack/AGENTS.md` |
| `Leonxlnx/taste-skill` | Taste as a skill: art direction, composition, restraint, and what separates a designed interface from a generated one. | `skills/Leonxlnx_taste-skill/skills/taste-skill/SKILL.md` |
| `pbakaus/impeccable` | Impeccable craft: a critique method for interfaces, with named failure modes and fixes. | `skills/pbakaus_impeccable/AGENTS.md` |
| `emilkowalski/skills` | Interaction and motion craft from Emil Kowalski: animation vocabulary, choreography, performance, UI critique (break-ui, emil-design-eng, apple-design). | `skills/emilkowalski_skills/README.md` |
| `GoogleChrome/modern-web-guidance` | Modern web platform guidance: current browser APIs, performance and accessibility practice. | `skills/GoogleChrome_modern-web-guidance/skills/modern-web-guidance/SKILL.md` |
| `anthropics/skills` | Reference skill set from Anthropic: skill structure, frontend design, doc authoring, tool building. | `skills/anthropics_skills/README.md` |
| `affaan-m/ECC` | Everything Claude Code (formerly affaan-m/everything-claude-code, which now redirects to affaan-m/ECC): a large collection of agent workflows, hooks and conventions. | `skills/affaan-m_ECC/AGENTS.md` |

## Resolved redirect

`affaan-m/everything-claude-code` now redirects to **`affaan-m/ECC`**. The vendored copy is under `skills/affaan-m_ECC/`.

## How to use them

- Planning and execution discipline: `obra_superpowers`, `OthmanAdi_planning-with-files`, `addyosmani_agent-skills`, `mattpocock_skills`.
- Shipping and verification: `garrytan_gstack`, `GoogleChrome_modern-web-guidance`.
- Design critique vocabulary (the bar this product is held to): `Leonxlnx_taste-skill`, `pbakaus_impeccable`, `emilkowalski_skills`.
- Reference skill structure and authoring: `anthropics_skills`, `affaan-m_ECC`.

`AGENTS.md` at the repository root is the binding summary. Where a vendored skill and `AGENTS.md` disagree, `AGENTS.md` wins for this repository.
