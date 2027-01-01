/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _SCHED_EMS_MODEL_H
#define _SCHED_EMS_MODEL_H

#include <linux/compiler.h>
#include <linux/cpumask.h>
#include <linux/sched_energy.h>

struct ems_energy_states {
	unsigned int nr_cap_states;
	const struct capacity_state *cap_states;
	unsigned int nr_idle_states;
	const struct idle_state *idle_states;
};

struct ems_opp {
	unsigned int freq;
	unsigned int capacity;
	unsigned int core_power;
	unsigned int shared_power;
	bool mapped;
};

struct ems_group {
	cpumask_t possible_cpus;
	struct ems_energy_states core;
	struct ems_energy_states shared;
	struct ems_opp *opps;
	unsigned int nr_opps;
	unsigned int ref_freq;
	unsigned int qos_min_class;
	unsigned int qos_max_class;
	bool dm_ready;
};

struct ems_model {
	unsigned int nr_groups;
	struct ems_group groups[];
};

extern const struct ems_model *ems_model_ptr;

static inline const struct ems_model *ems_model_get(void)
{
	return lockless_dereference(ems_model_ptr);
}

const struct ems_group *ems_group_for_cpu(const struct ems_model *model, int cpu);
int ems_group_check_policy(const struct cpumask *group);
int ems_model_error(void);
#ifdef CONFIG_DEBUG_FS
void ems_model_debug_init(void);
#else
static inline void ems_model_debug_init(void) { }
#endif

void ems_map_opp(const struct ems_group *group, struct ems_opp *opp);

#endif /* _SCHED_EMS_MODEL_H */
