# Vendored agent skills

These are the open-source skill repositories Ibrahim asked us to adopt engineering and design discipline from. They are vendored here, not linked, so any agent working in this repository reads them before it builds.

Read this index first, then the entry file of the skill that matches the work. Markdown only was vendored: entry files plus the reference files they point at. Images, binaries, sites and examples were left out.

**The rule (Ibrahim's terms):** the engineering method and the design method come from these sources and from nothing else. No invented process, no framework of our own, no borrowed convention from a blog post. If a build decision is not covered by one of these skills, say so in `PLAN.md` and make the smallest decision that ships.

## Engineering sources

| # | Source repo | What it covers | Entry file |
| --- | --- | --- | --- |
| 1 | `obra/superpowers` | Planning and disciplined execution habits for coding agents. | `skills/obra_superpowers/AGENTS.md` |
| 2 | `addyosmani/agent-skills` | How to write skills an agent will actually follow. | `skills/addyosmani_agent-skills/AGENTS.md` |
| 3 | `mattpocock/skills` | Types, testing, refactoring discipline, how to scope work. | `skills/mattpocock_skills/AGENTS.md` |
| 4 | `OthmanAdi/planning-with-files` | File-based planning: the plan lives in `PLAN.md` on disk. | `skills/OthmanAdi_planning-with-files/AGENTS.md` |
| 5 | `garrytan/gstack` | Shipping discipline: test value bar, release and support process. | `skills/garrytan_gstack/AGENTS.md` |
| 6 | `GoogleChrome/modern-web-guidance` | Modern platform guidance: current APIs, performance, accessibility. | `skills/GoogleChrome_modern-web-guidance/skills/modern-web-guidance/SKILL.md` |
| 7 | `anthropics/skills` | Reference skill set: skill structure, doc authoring, tool building. | `skills/anthropics_skills/README.md` |
| 8 | `affaan-m/ECC` | Everything Claude Code: agent workflows, hooks and conventions. | `skills/affaan-m_ECC/AGENTS.md` |
| 9 | `sickn33/agentic-awesome-skills` | Large catalogue (3000+ skills). **Catalogue index only.** | `skills/sickn33_agentic-awesome-skills/README.md`, `CATALOG.md` |
| 10 | `VoltAgent/awesome-agent-skills` | Large catalogue (1000+), as a README index. | `skills/VoltAgent_awesome-agent-skills/README.md` |
| 11 | `google/skills` | Google's skill collection. Entry docs and every `SKILL.md`. | `skills/google_skills/README.md` |
| 12 | `multica-ai/andrej-karpathy-skills` | Karpathy-derived engineering guidelines. | `skills/multica-ai_andrej-karpathy-skills/README.md` |
| 13 | `agentskills/agentskills` | The agent-skills specification and governance. | `skills/agentskills_agentskills/README.md` |
| 14 | `vercel-labs/skills` | Vercel Labs' skill collection and authoring tooling. | `skills/vercel-labs_skills/AGENTS.md` |
| 15 | `HoangNguyen0403/agent-skills-standard` | Broad skills standard, 800+ skill entry documents. | `skills/HoangNguyen0403_agent-skills-standard/README.md` |

## Design sources (his corrected list)

| # | Source repo | What was taken | Entry file |
| --- | --- | --- | --- |
| 16 | `google-labs-code/design.md` | The whole repository, markdown only. | `skills/google-labs-code_design.md/README.md` |
| 17 | `google-labs-code/stitch-skills` | Five skills: `design-md`, `stitch-loop`, `react-components`, `shadcn-ui`, `taste-design`. | `skills/google-labs-code_stitch-skills/plugins/stitch-utilities/skills/design-md/SKILL.md` |
| 18 | `VoltAgent/awesome-design-md` | 134 shipped `DESIGN.md` documents as reference material. | `skills/VoltAgent_awesome-design-md/README.md` |
| 19 | `anthropics/skills` | The `frontend-design` skill inside it. | `skills/anthropics_skills/skills/frontend-design/SKILL.md` |
| 20 | `Leonxlnx/taste-skill` | Taste as a skill: art direction, composition, restraint. | `skills/Leonxlnx_taste-skill/skills/taste-skill/SKILL.md` |
| 21 | `pbakaus/impeccable` | Craft critique method with named failure modes and fixes. | `skills/pbakaus_impeccable/AGENTS.md` |
| 22 | `emilkowalski/skills` | Interaction and motion craft, animation vocabulary, UI critique. | `skills/emilkowalski_skills/README.md` |
| 23 | `jakubkrehel/skills` | Five skills: `better-interface`, `better-ui`, `better-motion`, `better-typography`, `better-layout`. | `skills/jakubkrehel_skills/AGENTS.md` |
| 24 | `alexiseverage/aesthetic-frontend-skills` | Aesthetic system: glossary, standards and skill entries. | `skills/alexiseverage_aesthetic-frontend-skills/README.md` |
| 25 | `ibelick/ui-skills` | UI craft skills and their own `DESIGN.md`. | `skills/ibelick_ui-skills/AGENTS.md` |
| 26 | `addyosmani/agent-skills` | The `frontend-ui-engineering` skill inside it. | `skills/addyosmani_agent-skills/skills/frontend-ui-engineering/SKILL.md` |
| 27 | `vercel-labs/agent-skills` | The `vercel-react-best-practices` skill inside it. | `skills/vercel-labs_agent-skills/skills/react-best-practices/SKILL.md` |
| 28 | `finfin/awesome-frontend-skills` | Index of frontend craft skills. | `skills/finfin_awesome-frontend-skills/README.md` |
| 29 | `GoogleChrome/modern-web-guidance` | Already vendored as source 6. | `skills/GoogleChrome_modern-web-guidance/skills/modern-web-guidance/SKILL.md` |
| 30 | `full-stack-skills/tauri-skills` | 52 skills for Tauri v2 applications: app shell, plugins, IPC, packaging, and the frontend selection that goes with them. Relevant if the shell decision goes to Tauri. | `skills/full-stack-skills_tauri-skills/README.md`, `tauri-skills.md` |

## Slugs that changed

Three slugs in the earlier list did not resolve to what was meant. The corrected ones are what is vendored: `google-labs-code/design.md` (not `design-md`), the stitch skills live inside `google-labs-code/stitch-skills` (not a separate `stitch-loop` repository), and `frontend-design` lives inside `anthropics/skills` (not a separate repository).

`alexpate/awesome-design-systems` was on an earlier list and is not on the corrected one, so it is not vendored.

## Libraries, not skills

Tailwind CSS, shadcn/ui, Radix UI, TanStack, React Hook Form, Vaul and Motion are runtime libraries, not skills. They are never vendored as markdown. They are recorded with pinned versions in `ARCHITECTURE.md`, together with the plain statement that a native JUCE app needs none of them.

## Large sources: what was vendored and what was not

Sources 9 and 10 advertise thousands of skills; their full trees are hundreds of megabytes, so only their catalogue index and entry documentation are vendored. Sources 11, 15, 24 and 18 are large but structured: entry documents and every skill's `SKILL.md` (or, for 18, every design document) are vendored; nested reference folders are not.

An individual skill is pulled out of a catalogue only when a build step actually needs it. Record the pull here before using it.

| Skill pulled | From | Why | Date |
| --- | --- | --- | --- |
| _none yet_ | | | |

## How to use them

- Planning and execution: `obra_superpowers`, `OthmanAdi_planning-with-files`, `addyosmani_agent-skills`, `mattpocock_skills`, `multica-ai_andrej-karpathy-skills`.
- Skill structure and specification: `agentskills_agentskills`, `vercel-labs_skills`, `anthropics_skills`, `affaan-m_ECC`.
- Shipping and verification: `garrytan_gstack`, `GoogleChrome_modern-web-guidance`.
- Writing and judging the faceplate: `google-labs-code/design.md`, `google-labs-code/stitch-skills` (`design-md`, `taste-design`), `VoltAgent_awesome-design-md`, `anthropics_skills/skills/frontend-design`, `Leonxlnx_taste-skill`, `pbakaus_impeccable`, `emilkowalski_skills`, `jakubkrehel_skills`, `alexiseverage_aesthetic-frontend-skills`, `ibelick_ui-skills`, `addyosmani_agent-skills/skills/frontend-ui-engineering`, `finfin_awesome-frontend-skills`.
- Discovery: `sickn33_agentic-awesome-skills`, `VoltAgent_awesome-agent-skills`, `google_skills`, `HoangNguyen0403_agent-skills-standard`.

`AGENTS.md` at the repository root is the binding summary. Where a vendored skill and `AGENTS.md` disagree, `AGENTS.md` wins for this repository.
