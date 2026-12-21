# Accessibility Statement

**Eidolon** aims to make computational biology and evolutionary simulation accessible across both interactive visual workstations and non-visual/scriptable workflows.

## Supported Accessible Workflows

- **Headless CLI & Structured Data Exports**: Every simulation, batch parameter sweep, benchmark, and analysis workflow can be run without a GUI via `eidolon run --headless`, exporting structured **CSV**, **JSON**, and **SQLite3 / PostgreSQL** datasets compatible with screen readers and external analysis tools.
- **High-Contrast Scientific UI**: The Dear ImGui workstation uses a dark charcoal background (`#0D1014`) with high-contrast text and distinct colour-coded overlays, alongside text-based telemetry readouts for all population, guild, genetic, and environmental metrics.
- **Non-Colour-Only Indicators**: Organism Inspector, Family Tree, and Scientific Figures pair colour encoding with explicit numeric values, labels, and status text (`[ACTIVE]`, `[EXTINCT]`, `[DECEASED]`, `Awake`/`Sleeping`/`Torpor`).

## Reporting Accessibility Issues

If you encounter barriers in the Dear ImGui workstation, keyboard navigation, colour contrast, CLI output, or documentation, please open an issue using the **Accessibility Issue** template in `.github/ISSUE_TEMPLATE/accessibility.yml`.
