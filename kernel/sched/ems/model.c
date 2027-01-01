/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Exynos9810 read-only scheduler energy model adapter.
 *
 * The first port validates existing DT energy tables, CPU topology and
 * CPUFreq OPPs. It deliberately does not alter task placement, migration,
 * eHMP, SchedTune or CPUFreq governor decisions.
 */
#include <linux/cpu.h>
#include <linux/cpufreq.h>
#include <linux/init.h>
#include <linux/of.h>
#include <linux/sched_energy.h>
#include <linux/sort.h>
#include <linux/topology.h>
#include <linux/workqueue.h>

#include "model.h"

const struct ems_model *ems_model_ptr __read_mostly;
static int model_error = -EAGAIN;
static unsigned int retries = 5;

static void ems_model_retry(struct work_struct *work);
static DECLARE_DELAYED_WORK(ems_model_work, ems_model_retry);

const struct ems_group *ems_group_for_cpu(const struct ems_model *model, int cpu)
{
	unsigned int i;

	if (!model)
		return NULL;
	for (i = 0; i < model->nr_groups; i++)
		if (cpumask_test_cpu(cpu, &model->groups[i].possible_cpus))
			return &model->groups[i];
	return NULL;
}

int ems_model_error(void)
{
	return READ_ONCE(model_error);
}

static int ems_check_policy(const struct cpumask *group,
			    unsigned int *reference)
{
	struct cpufreq_policy *policy;
	unsigned int cpu;
	bool matches;
	int ret = -EAGAIN;

	for_each_cpu_and(cpu, group, cpu_online_mask) {
		policy = cpufreq_cpu_get(cpu);
		if (!policy)
			return -EAGAIN;

		down_read(&policy->rwsem);
		matches = cpumask_equal(policy->related_cpus, group);
		if (matches && reference) {
			unsigned int ref = cpufreq_capacity_ref_freq(&policy->cpuinfo);

			matches = ref && (!*reference || *reference == ref);
			if (matches)
				*reference = ref;
		}
		up_read(&policy->rwsem);
		cpufreq_cpu_put(policy);

		if (!matches)
			return -EINVAL;
		ret = 0;
	}
	return ret;
}

int ems_group_check_policy(const struct cpumask *group)
{
	return ems_check_policy(group, NULL);
}

static bool ems_same_states(const struct ems_energy_states *a,
			    const struct ems_energy_states *b)
{
	unsigned int i;

	if (a->nr_cap_states != b->nr_cap_states ||
	    a->nr_idle_states != b->nr_idle_states)
		return false;

	for (i = 0; i < a->nr_cap_states; i++)
		if (a->cap_states[i].cap != b->cap_states[i].cap ||
		    a->cap_states[i].power != b->cap_states[i].power)
			return false;

	for (i = 0; i < a->nr_idle_states; i++)
		if (a->idle_states[i].power != b->idle_states[i].power)
			return false;
	return true;
}

static int ems_read_states(struct device_node *node, unsigned int cpu,
			   unsigned int level, struct ems_energy_states *states)
{
	const struct sched_group_energy *energy;
	struct device_node *costs;
	int busy, idle, ret = 0;
	unsigned int i, previous = 0;

	energy = sge_array[cpu][level];
	costs = of_parse_phandle(node, "sched-energy-costs", level);
	if (!costs || !energy) {
		ret = -ENODATA;
		goto out;
	}

	busy = of_property_count_u32_elems(costs, "busy-cost-data");
	idle = of_property_count_u32_elems(costs, "idle-cost-data");
	if (busy <= 0 || busy % 2 || idle <= 0 ||
	    busy / 2 != energy->nr_cap_states ||
	    idle != energy->nr_idle_states ||
	    !energy->cap_states || !energy->idle_states) {
		ret = -EINVAL;
		goto out;
	}

	for (i = 0; i < energy->nr_cap_states; i++) {
		unsigned int cap = energy->cap_states[i].cap;

		if (!cap || cap < previous || cap > SCHED_CAPACITY_SCALE) {
			ret = -EINVAL;
			goto out;
		}
		previous = cap;
	}

	states->nr_cap_states = energy->nr_cap_states;
	states->cap_states = energy->cap_states;
	states->nr_idle_states = energy->nr_idle_states;
	states->idle_states = energy->idle_states;
out:
	of_node_put(costs);
	return ret;
}

static int ems_opp_compare(const void *a, const void *b)
{
	const struct ems_opp *oa = a;
	const struct ems_opp *ob = b;

	return (oa->freq > ob->freq) - (oa->freq < ob->freq);
}

static int ems_read_opps(struct ems_group *group, const struct cpumask *cpus)
{
	struct cpufreq_frequency_table *entry;
	struct cpufreq_policy *policy;
	struct ems_opp *opps;
	unsigned int count = 0, i = 0, cpu;
	int ret = -EAGAIN;

	cpu = cpumask_first_and(cpus, cpu_online_mask);
	if (cpu >= nr_cpu_ids)
		return -EAGAIN;
	policy = cpufreq_cpu_get(cpu);
	if (!policy)
		return -EAGAIN;

	down_read(&policy->rwsem);
	if (!policy->freq_table ||
	    cpufreq_capacity_ref_freq(&policy->cpuinfo) != group->ref_freq ||
	    !cpumask_equal(policy->related_cpus, cpus)) {
		ret = -EINVAL;
		goto out;
	}

	cpufreq_for_each_valid_entry(entry, policy->freq_table)
		count++;
	if (!count) {
		ret = -ENODATA;
		goto out;
	}

	opps = kcalloc(count, sizeof(*opps), GFP_KERNEL);
	if (!opps) {
		ret = -ENOMEM;
		goto out;
	}
	cpufreq_for_each_valid_entry(entry, policy->freq_table)
		opps[i++].freq = entry->frequency;

	up_read(&policy->rwsem);
	cpufreq_cpu_put(policy);

	sort(opps, count, sizeof(*opps), ems_opp_compare, NULL);
	for (i = 0; i < count; i++) {
		if (i && opps[i].freq == opps[i - 1].freq) {
			kfree(opps);
			return -EINVAL;
		}
		ems_map_opp(group, &opps[i]);
	}

	group->opps = opps;
	group->nr_opps = count;
	return 0;
out:
	up_read(&policy->rwsem);
	cpufreq_cpu_put(policy);
	return ret;
}

static int ems_read_group(struct ems_group *group, const struct cpumask *cpus)
{
	unsigned int first = cpumask_first(cpus), i;
	int package = topology_physical_package_id(first);
	unsigned int cpu, qos_min, qos_max;
	bool dm_ready;
	int ret;

	ret = ems_check_policy(cpus, &group->ref_freq);
	if (ret)
		return ret;
	ret = exynos_cpufreq_qos_classes(cpus, &qos_min, &qos_max, &dm_ready);
	if (ret)
		return ret;

	for_each_cpu(cpu, cpus) {
		struct ems_energy_states core, shared;
		struct device_node *node;

		if (topology_physical_package_id(cpu) != package ||
		    !cpumask_equal(cpu_coregroup_mask(cpu), cpus))
			return -EINVAL;

		node = of_get_cpu_node(cpu, NULL);
		if (!node)
			return -ENODATA;
		ret = ems_read_states(node, cpu, SD_LEVEL0, &core);
		if (!ret)
			ret = ems_read_states(node, cpu, SD_LEVEL1, &shared);
		of_node_put(node);
		if (ret)
			return ret;

		if (core.nr_cap_states != shared.nr_cap_states)
			return -EINVAL;
		for (i = 0; i < core.nr_cap_states; i++)
			if (core.cap_states[i].cap != shared.cap_states[i].cap)
				return -EINVAL;

		if (cpu == first) {
			group->core = core;
			group->shared = shared;
		} else if (!ems_same_states(&group->core, &core) ||
			   !ems_same_states(&group->shared, &shared)) {
			return -EINVAL;
		}
	}

	cpumask_copy(&group->possible_cpus, cpus);
	group->qos_min_class = qos_min;
	group->qos_max_class = qos_max;
	group->dm_ready = dm_ready;
	return ems_read_opps(group, cpus);
}

static void ems_free_model(struct ems_model *model)
{
	unsigned int i;

	if (!model)
		return;
	for (i = 0; i < model->nr_groups; i++)
		kfree(model->groups[i].opps);
	kfree(model);
}

static int ems_build_model(struct ems_model *candidate)
{
	cpumask_t covered;
	unsigned int cpu;
	int ret = 0;

	cpumask_clear(&covered);
	get_online_cpus();
	for_each_possible_cpu(cpu) {
		const struct cpumask *group = cpu_coregroup_mask(cpu);

		if (cpumask_test_cpu(cpu, &covered))
			continue;
		if (topology_physical_package_id(cpu) < 0) {
			ret = -EAGAIN;
			break;
		}
		if (!cpumask_test_cpu(cpu, group) ||
		    !cpumask_subset(group, cpu_possible_mask) ||
		    cpumask_intersects(group, &covered)) {
			ret = -EINVAL;
			break;
		}
		ret = ems_read_group(&candidate->groups[candidate->nr_groups],
				     group);
		if (ret)
			break;
		candidate->nr_groups++;
		cpumask_or(&covered, &covered, group);
	}
	put_online_cpus();

	if (ret)
		return ret;
	return cpumask_equal(&covered, cpu_possible_mask) ? 0 : -ENODATA;
}

static int ems_model_prepare(void)
{
	struct ems_model *candidate;
	int ret;

	if (!READ_ONCE(sched_energy_costs_loaded))
		return -ENODATA;
	candidate = kzalloc(sizeof(*candidate) +
			    sizeof(candidate->groups[0]) * num_possible_cpus(),
			    GFP_KERNEL);
	if (!candidate)
		return -ENOMEM;

	ret = ems_build_model(candidate);
	if (ret) {
		ems_free_model(candidate);
		return ret;
	}

	smp_store_release(&ems_model_ptr, candidate);
	return 0;
}

static void ems_model_retry(struct work_struct *work)
{
	int ret;

	if (ems_model_get())
		return;
	ret = ems_model_prepare();
	WRITE_ONCE(model_error, ret);
	if (!ret)
		return;
	if ((ret == -EAGAIN || ret == -ENOMEM) && retries) {
		retries--;
		schedule_delayed_work(&ems_model_work, HZ);
	}
}

static void ems_queue_model_prepare(void)
{
	if (!ems_model_get())
		mod_delayed_work(system_wq, &ems_model_work, 0);
}

static int ems_policy_notify(struct notifier_block *nb, unsigned long event,
			     void *data)
{
	if (event == CPUFREQ_CREATE_POLICY || event == CPUFREQ_NOTIFY)
		ems_queue_model_prepare();
	return NOTIFY_DONE;
}

static struct notifier_block ems_policy_notifier = {
	.notifier_call = ems_policy_notify,
};

static int ems_cpu_notify(struct notifier_block *nb, unsigned long event,
			  void *data)
{
	switch (event & ~CPU_TASKS_FROZEN) {
	case CPU_ONLINE:
	case CPU_DOWN_FAILED:
		ems_queue_model_prepare();
		break;
	}
	return NOTIFY_DONE;
}

static struct notifier_block ems_cpu_notifier = {
	.notifier_call = ems_cpu_notify,
};

static int __init ems_model_init(void)
{
	int ret;

	ems_model_debug_init();
	if (!READ_ONCE(sched_energy_costs_loaded)) {
		WRITE_ONCE(model_error, -ENODATA);
		return 0;
	}

	ret = cpufreq_register_notifier(&ems_policy_notifier,
					CPUFREQ_POLICY_NOTIFIER);
	if (ret) {
		WRITE_ONCE(model_error, ret);
		return 0;
	}
	ret = register_hotcpu_notifier(&ems_cpu_notifier);
	if (ret)
		pr_warn("EMS: hotplug notifier unavailable: %d\n", ret);

	mod_delayed_work(system_wq, &ems_model_work, 0);
	return 0;
}
late_initcall(ems_model_init);
