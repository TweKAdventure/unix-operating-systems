#define pr_fmt(fmt) KBUILD_MODNAME ": " fmt

#include <linux/compiler.h>
#include <linux/delay.h>
#include <linux/errno.h>
#include <linux/init.h>
#include <linux/module.h>
#include <linux/printk.h>
#include <linux/proc_fs.h>
#include <linux/random.h>
#include <linux/seq_file.h>
#include <linux/workqueue.h>

#define JOB_COUNT 4

struct lab_job {
	struct work_struct work;
	unsigned int id;
	unsigned int stage_count;
	unsigned int stage_ms;
	unsigned int stage;
};

static struct workqueue_struct *lab_queue;
static struct proc_dir_entry *lab_entry;
static struct lab_job jobs[JOB_COUNT];

static void lab_run(struct work_struct *work)
{
	struct lab_job *job = container_of(work, struct lab_job, work);
	unsigned int stage;

	for (stage = 1; stage <= job->stage_count; stage++) {
		WRITE_ONCE(job->stage, stage);
		pr_info("job %u: stage %u/%u (%u ms)\n", job->id, stage,
			job->stage_count, job->stage_ms);
		msleep(job->stage_ms);
	}

	WRITE_ONCE(job->stage, job->stage_count + 1);
	pr_info("job %u: completed\n", job->id);
}

static int lab_show(struct seq_file *file, void *data)
{
	unsigned int i;

	seq_puts(file, "ID STATUS STAGE TOTAL STAGE_MS\n");
	for (i = 0; i < JOB_COUNT; i++) {
		const struct lab_job *job = &jobs[i];
		unsigned int stage = READ_ONCE(job->stage);
		const char *status = "running";

		if (stage == 0) {
			status = "queued";
		} else if (stage > job->stage_count) {
			status = "completed";
			stage = job->stage_count;
		}

		seq_printf(file, "%u %s %u %u %u\n", job->id, status, stage,
			   job->stage_count, job->stage_ms);
	}

	return 0;
}

static int __init lab_init(void)
{
	unsigned int i;

	lab_queue = alloc_ordered_workqueue("tsulab4", 0);
	if (!lab_queue)
		return -ENOMEM;

	for (i = 0; i < JOB_COUNT; i++) {
		struct lab_job *job = &jobs[i];

		job->id = i + 1;
		job->stage_count = 3 + get_random_u32_below(3);
		job->stage_ms = 1000 + get_random_u32_below(501);
		INIT_WORK(&job->work, lab_run);
	}

	lab_entry = proc_create_single("tsulab", 0444, NULL, lab_show);
	if (!lab_entry) {
		destroy_workqueue(lab_queue);
		return -ENOMEM;
	}

	for (i = 0; i < JOB_COUNT; i++)
		queue_work(lab_queue, &jobs[i].work);

	pr_info("queued %u jobs\n", JOB_COUNT);
	return 0;
}

static void __exit lab_exit(void)
{
	proc_remove(lab_entry);
	flush_workqueue(lab_queue);
	destroy_workqueue(lab_queue);
	pr_info("unloaded: %u jobs completed, 0 cancelled\n", JOB_COUNT);
}

module_init(lab_init);
module_exit(lab_exit);

MODULE_LICENSE("GPL");