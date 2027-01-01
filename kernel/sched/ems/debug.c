/* SPDX-License-Identifier: GPL-2.0 */
#include <linux/cpu.h>
#include <linux/debugfs.h>
#include <linux/seq_file.h>

#include "model.h"

static int ems_model_show(struct seq_file *m, void *unused)
{
	const struct ems_model *model = ems_model_get();
	unsigned int i, j;

	if (!model) {
		seq_printf(m, "model=unavailable error=%d\n", ems_model_error());
		return 0;
	}

	seq_printf(m, "model=ready groups=%u cost=relative placement=unchanged\n",
		   model->nr_groups);
	get_online_cpus();
	for (i = 0; i < model->nr_groups; i++) {
		const struct ems_group *group = &model->groups[i];
		cpumask_t online;

		cpumask_and(&online, &group->possible_cpus, cpu_online_mask);
		{
			int policy = ems_group_check_policy(&group->possible_cpus);

			seq_printf(m,
				   "group=%u possible=%*pbl online=%*pbl policy=%s "
				   "ref_khz=%u qos_min=%u qos_max=%u dm_ready=%u "
				   "core_states=%u idle_states=%u shared_states=%u opps=%u\n",
				   i, cpumask_pr_args(&group->possible_cpus),
				   cpumask_pr_args(&online),
				   !policy ? "available" :
				   policy == -EAGAIN ? "unavailable" : "mismatch",
				   group->ref_freq, group->qos_min_class,
				   group->qos_max_class, group->dm_ready,
				   group->core.nr_cap_states, group->core.nr_idle_states,
				   group->shared.nr_cap_states, group->nr_opps);
		}

		for (j = 0; j < group->nr_opps; j++) {
			const struct ems_opp *opp = &group->opps[j];

			seq_printf(m,
				   "  opp[%u] khz=%u mapped=%u capacity=%u "
				   "core_cost=%u shared_cost=%u\n",
				   j, opp->freq, opp->mapped, opp->capacity,
				   opp->core_power, opp->shared_power);
		}
	}
	put_online_cpus();
	return 0;
}

static int ems_model_open(struct inode *inode, struct file *file)
{
	return single_open(file, ems_model_show, NULL);
}

static const struct file_operations ems_model_fops = {
	.open = ems_model_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = single_release,
};

void ems_model_debug_init(void)
{
	struct dentry *root = debugfs_create_dir("ems", NULL);

	if (IS_ERR_OR_NULL(root))
		return;
	debugfs_create_file("model", 0444, root, NULL, &ems_model_fops);
}
