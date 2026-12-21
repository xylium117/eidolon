#include "eidolon/analytics/analytics.h"

#include <math.h>
#include <string.h>

float eid_analytics_shannon_entropy(const eid_species_registry_t* reg) {
    if (!reg || reg->count == 0U) {
        return 0.0f;
    }
    double total = 0.0;
    for (uint32_t i = 0; i < reg->count; ++i) {
        total += (double)reg->records[i].member_count;
    }
    if (total <= 0.0) {
        return 0.0f;
    }
    double h = 0.0;
    for (uint32_t i = 0; i < reg->count; ++i) {
        uint32_t c = reg->records[i].member_count;
        if (c == 0U)
            continue;
        double p = (double)c / total;
        h -= p * log(p);
    }
    return (float)h;
}

float eid_analytics_pearson_r(const float* x, const float* y, uint32_t count) {
    if (!x || !y || count < 2U) {
        return 0.0f;
    }
    double sx = 0.0, sy = 0.0;
    for (uint32_t i = 0; i < count; ++i) {
        sx += (double)x[i];
        sy += (double)y[i];
    }
    double mx = sx / (double)count;
    double my = sy / (double)count;
    double num = 0.0, dx2 = 0.0, dy2 = 0.0;
    for (uint32_t i = 0; i < count; ++i) {
        double dx = (double)x[i] - mx;
        double dy = (double)y[i] - my;
        num += dx * dy;
        dx2 += dx * dx;
        dy2 += dy * dy;
    }
    double denom = sqrt(dx2 * dy2);
    if (denom < 1e-12) {
        return 0.0f;
    }
    double r = num / denom;
    if (r > 1.0)
        r = 1.0;
    if (r < -1.0)
        r = -1.0;
    return (float)r;
}

void eid_analytics_compute(eid_analytics_report_t* report, const eid_organism_store_t* store,
                           const eid_species_registry_t* reg, uint32_t prev_population,
                           uint32_t prev_active_species) {
    if (!report || !store) {
        return;
    }
    memset(report, 0, sizeof(*report));

    double sum[EID_GENE_COUNT] = {0.0};
    double sq[EID_GENE_COUNT] = {0.0};
    double s_speed = 0.0, s_size = 0.0, s_eff = 0.0, s_off = 0.0;
    uint32_t alive = 0U;

    for (uint32_t i = 0; i < store->high_water; ++i) {
        if (!store->pool.alive[i])
            continue;
        alive += 1U;
        for (int g = 0; g < EID_GENE_COUNT; ++g) {
            double v = (double)store->genomes[i].genes[g];
            sum[g] += v;
            sq[g] += v * v;
        }
        s_speed += (double)store->genomes[i].genes[EID_GENE_MAX_SPEED];
        s_size += (double)store->genomes[i].genes[EID_GENE_BODY_SIZE];
        s_eff += (double)store->genomes[i].genes[EID_GENE_METABOLIC_EFFICIENCY];
        s_off += (double)store->offspring_count[i];
    }

    if (alive > 0U) {
        double inv = 1.0 / (double)alive;
        for (int g = 0; g < EID_GENE_COUNT; ++g) {
            double m = sum[g] * inv;
            double v = sq[g] * inv - m * m;
            if (v < 0.0)
                v = 0.0;
            report->trait_mean[g] = (float)m;
            report->trait_variance[g] = (float)v;
        }

        if (alive >= 2U) {
            double ms = s_speed * inv, mz = s_size * inv, me = s_eff * inv, mo = s_off * inv;
            double ns = 0.0, ds2 = 0.0, nz = 0.0, dz2 = 0.0, ne = 0.0, de2 = 0.0, do2 = 0.0;
            for (uint32_t i = 0; i < store->high_water; ++i) {
                if (!store->pool.alive[i])
                    continue;
                double ds = (double)store->genomes[i].genes[EID_GENE_MAX_SPEED] - ms;
                double dz = (double)store->genomes[i].genes[EID_GENE_BODY_SIZE] - mz;
                double de = (double)store->genomes[i].genes[EID_GENE_METABOLIC_EFFICIENCY] - me;
                double dof = (double)store->offspring_count[i] - mo;
                ns += ds * dof;
                ds2 += ds * ds;
                nz += dz * dof;
                dz2 += dz * dz;
                ne += de * dof;
                de2 += de * de;
                do2 += dof * dof;
            }
            if (ds2 > 1e-12 && do2 > 1e-12)
                report->corr_speed_offspring = (float)(ns / sqrt(ds2 * do2));
            if (dz2 > 1e-12 && do2 > 1e-12)
                report->corr_size_offspring = (float)(nz / sqrt(dz2 * do2));
            if (de2 > 1e-12 && do2 > 1e-12)
                report->corr_eff_offspring = (float)(ne / sqrt(de2 * do2));
        }
    }

    if (reg) {
        report->active_species = reg->active_count;
        report->total_species = reg->count;
        report->species_shannon_entropy = eid_analytics_shannon_entropy(reg);
        if (prev_active_species > 0U) {
            if (reg->active_count >= prev_active_species + 3U) {
                report->emergence_flags |= EID_EMERGE_SPECIATION_BURST;
            }
            if (reg->active_count * 2U <= prev_active_species && prev_active_species >= 4U) {
                report->emergence_flags |= EID_EMERGE_MASS_EXTINCTION;
            }
        }
    }

    if (prev_population >= 20U && alive * 2U <= prev_population) {
        report->emergence_flags |= EID_EMERGE_POP_COLLAPSE;
    }
    if (prev_population > 0U && alive > 0U && alive <= 12U) {
        report->emergence_flags |= EID_EMERGE_BOTTLENECK;
    }
}
