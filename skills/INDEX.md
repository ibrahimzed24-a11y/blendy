# Vendored agent skills

These are the open-source skill repositories Ibrahim asked us to adopt engineering discipline from. They are vendored here, not linked, so any agent working in this repository reads them before it builds.

Read this index first, then the entry file of the skill that matches the work. Markdown only was vendored: entry files plus the reference files they point at. Images, binaries, sites and examples were left out.

**The rule (Ibrahim's terms):** the engineering method comes from these eighteen sources and from nothing else. No invented process, no framework of our own, no borrowed convention from a blog post. If a build decision is not covered by one of these skills, say so in `PLAN.md` and make the smallest decision that ships.

## Sources

| # | Source repo | What it covers | Entry file |
| --- | --- | --- | --- |
| 1 | `obra/superpowers` | Planning and disciplined execution habits for coding agents: brainstorming, writing plans, executing plans in small verified steps. | `skills/obra_superpowers/AGENTS.md` |
| 2 | `addyosmani/agent-skills` | Agent skill patterns from Addy Osmani: how to write skills an agent will actually follow, plus adoption guides. | `skills/addyosmani_agent-skills/AGENTS.md` |
| 3 | `mattpocock/skills` | TypeScript-first engineering skills: types, testing, refactoring discipline, how to scope work. | `skills/mattpocock_skills/AGENTS.md` |
| 4 | `OthmanAdi/planning-with-files` | File-based planning: keep the plan in `PLAN.md` on disk so work survives context loss, with milestones and progress tracking. | `skills/OthmanAdi_planning-with-files/AGENTS.md` |
| 5 | `garrytan/gstack` | Shipping discipline: test value bar, release and support process for shipped software. | `skills/garrytan_gstack/AGENTS.md` |
| 6 | `Leonxlnx/taste-skill` | Taste as a skill: art direction, composition, restraint, and what separates a designed interface from a generated one. | `skills/Leonxlnx_taste-skill/skills/taste-skill/SKILL.md` |
| 7 | `pbakaus/impeccable` | Impeccable craft: a critique method for interfaces, with named failure modes and fixes. | `skills/pbakaus_impeccable/AGENTS.md` |
| 8 | `emilkowalski/skills` | Interaction and motion craft: animation vocabulary, choreography, performance, UI critique. | `skills/emilkowalski_skills/README.md` |
| 9 | `GoogleChrome/modern-web-guidance` | Modern web platform guidance: current browser APIs, performance and accessibility practice. | `skills/GoogleChrome_modern-web-guidance/skills/modern-web-guidance/SKILL.md` |
| 10 | `anthropics/skills` | Reference skill set from Anthropic: skill structure, frontend design, doc authoring, tool building. | `skills/anthropics_skills/README.md` |
| 11 | `affaan-m/ECC` | Everything Claude Code: a large collection of agent workflows, hooks and conventions. | `skills/affaan-m_ECC/AGENTS.md` |
| 12 | `sickn33/agentic-awesome-skills` | Large catalogue (3000+ skills) of agentic skills. **Catalogue index vendored only.** | `skills/sickn33_agentic-awesome-skills/README.md`, `CATALOG.md` |
| 13 | `VoltAgent/awesome-agent-skills` | Large catalogue (1000+) of agent skills, as a README index. | `skills/VoltAgent_awesome-agent-skills/README.md` |
| 14 | `google/skills` | Google's own skill collection (ads, analytics, cloud, developers, identity, platform devices). Entry documents and every `SKILL.md` vendored; their per-skill reference folders are pulled on demand. | `skills/google_skills/README.md` |
| 15 | `multica-ai/andrej-karpathy-skills` | Karpathy-derived engineering guidelines as a small skill. | `skills/multica-ai_andrej-karpathy-skills/README.md` |
| 16 | `agentskills/agentskills` | The agent-skills specification and governance: what a skill is, how it is discovered and loaded. | `skills/agentskills_agentskills/README.md` |
| 17 | `vercel-labs/skills` | Vercel Labs' skill collection and tooling for authoring and validating skills. | `skills/vercel-labs_skills/AGENTS.md` |
| 18 | `HoangNguyen0403/agent-skills-standard` | A broad skills standard: architecture, benchmarks and 800+ skill entry documents. Top-level docs and every `SKILL.md` vendored; deeper references pulled on demand. | `skills/HoangNguyen0403_agent-skills-standard/README.md` |

## Resolved redirect

`affaan-m/everything-claude-code` now redirects to **`affaan-m/ECC`**. The vendored copy is under `skills/affaan-m_ECC/`.

## Large catalogues: what was vendored and what was not

Sources 12 and 13 advertise thousands of skills. Their full trees are hundreds of megabytes, so only their catalogue index and their own entry documentation are vendored. Sources 14 and 18 are large but structured: their entry documents and every skill's `SKILL.md` are vendored, and their nested reference folders are not.

An individual skill is pulled out of a catalogue only when a build step actually needs it. Record the pull here before using it.

| Skill pulled | From | Why | Date |
| --- | --- | --- | --- |
| _none yet_ | | | |

## How to use them

- Planning and execution discipline: `obra_superpowers`, `OthmanAdi_planning-with-files`, `addyosmani_agent-skills`, `mattpocock_skills`, `multica-ai_andrej-karpathy-skills`.
- Skill structure and specification: `agentskills_agentskills`, `vercel-labs_skills`, `anthropics_skills`, `affaan-m_ECC`.
- Shipping and verification: `garrytan_gstack`, `GoogleChrome_modern-web-guidance`.
- Design critique vocabulary (the bar this product is held to): `Leonxlnx_taste-skill`, `pbakaus_impeccable`, `emilkowalski_skills`.
- Discovery: `sickn33_agentic-awesome-skills`, `VoltAgent_awesome-agent-skills`, `google_skills`, `HoangNguyen0403_agent-skills-standard`.

`AGENTS.md` at the repository root is the binding summary. Where a vendored skill and `AGENTS.md` disagree, `AGENTS.md` wins for this repository.
