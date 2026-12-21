# Eidolon Phase 1 Mathematical Models

## 1. Movement Integration

Each organism updates its velocity toward a desired steering direction (either along the local nutrient gradient or a stochastic wander direction), clamped by acceleration and maximum speed:

\[
v_{t+\Delta t} = \operatorname{clamp}_{\|v\|\le v_{\max}}\left(v_t + \operatorname{clamp}_{\|\Delta v\|\le a_{\max}\Delta t}(v_{\text{desired}} - v_t)\right)
\]

\[
x_{t+\Delta t} = \operatorname{boundary}\left(x_t + v_{t+\Delta t}\Delta t\right)
\]

## 2. Metabolic Energy Budget

For each tick with step \(\Delta t\):

\[
E_{t+\Delta t} = \min\!\left(E_{\max},\; E_t + E_{\text{food}} - E_{\text{basal}} - E_{\text{movement}} - E_{\text{sensing}}\right)
\]

where:

- \(M = \text{body\_size}^2\) (2D area-proportional mass)
- \(E_{\text{basal}} = \frac{0.45\,M^{0.75}}{\eta}\,\Delta t\) (\(\eta\) is metabolic efficiency)
- \(E_{\text{movement}} = k_m\,M^{\alpha}\,\|v\|^{\beta}\,\Delta t\) (default \(k_m = 0.0028, \alpha = 0.75, \beta = 2.0\))
- \(E_{\text{sensing}} = k_s\,r_{\text{sense}}\,\Delta t\)

These coupled trade-offs prevent any single trait extreme from dominating without energy cost.

## 3. Nutrient Diffusion & Stability

The nutrient scalar field \(N\) evolves using an explicit 2D five-point finite-difference stencil with double buffering:

\[
N_{i,j}^{t+1} = N_{i,j}^{t} + \lambda\left(N_{i+1,j}^{t} + N_{i-1,j}^{t} + N_{i,j+1}^{t} + N_{i,j-1}^{t} - 4N_{i,j}^{t}\right)
\]

with \(\lambda = \frac{D_N\,\Delta t}{\Delta x^2}\). To satisfy the explicit 2D stability criterion \(0 \le \lambda \le \frac{1}{4}\), `eid_world_diffuse_nutrients` automatically subdivides the update into `substeps` using a conservative safety threshold of \(\lambda_{\text{safe}} = 0.20\). All cell values are clamped to \([0, N_{\max}]\).

## 4. Nutrient Regeneration

\[
N_{i,j}^{t+\Delta t} = \operatorname{clamp}_{[0, N_{\max}]}\!\left(N_{i,j}^t + r\left(1 - \frac{N_{i,j}^t}{N_{\max}}\right)(N_{i,j}^t + 0.25)\Delta t\right)
\]

The small floor term (`+ 0.25`) allows depleted cells to recover smoothly while remaining bounded by the cell carrying capacity \(N_{\max}\).

## 5. Genetic Mutation & Distance

Each gene \(g_i\) mutates independently with probability \(p_{\text{mut}} \cdot s_p\):

\[
g_i' = \operatorname{clamp}_{[g_{i,\min}, g_{i,\max}]}\!\left(g_i + \sigma_i\,\epsilon\right), \quad \epsilon \sim \mathcal{N}(0, 1)
\]

where \(\sigma_i = (g_{i,\max} - g_{i,\min}) \cdot \text{mutation\_strength} \cdot s_\sigma\), scaled further by `rare_large_scale` during rare large-scale mutation events.

Normalized weighted Euclidean genetic distance between genomes \(a\) and \(b\):

\[
d(a, b) = \sqrt{\frac{\sum_{i=1}^{n} w_i(\hat{a}_i - \hat{b}_i)^2}{\sum_{i=1}^{n} w_i}} \in [0, 1]
\]

where \(\hat{a}_i = (a_i - g_{i,\min}) / (g_{i,\max} - g_{i,\min})\).
