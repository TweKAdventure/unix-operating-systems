#include <linux/errno.h>
#include <linux/init.h>
#include <linux/mm.h>
#include <linux/module.h>
#include <linux/printk.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/sysinfo.h>

static struct proc_dir_entry *lab_os3_entry;

static int lab_os3_show(struct seq_file *file, void *data)
{
	struct sysinfo memory;
	unsigned long available_pages;

	si_meminfo(&memory);
	available_pages = si_mem_available();

	seq_printf(file, "MemTotal:     %llu kB\n",
		   (unsigned long long)memory.totalram << (PAGE_SHIFT - 10));
	seq_printf(file, "MemAvailable: %llu kB\n",
		   (unsigned long long)available_pages << (PAGE_SHIFT - 10));
	return 0;
}

static int __init lab_os3_init(void)
{
	lab_os3_entry = proc_create_single("tsulab", 0444, NULL, lab_os3_show);
	if (!lab_os3_entry)
		return -ENOMEM;

	pr_info("Welcome to the Tomsk State University\n");
	return 0;
}

static void __exit lab_os3_exit(void)
{
	proc_remove(lab_os3_entry);
	pr_info("Tomsk State University forever!\n");
}

module_init(lab_os3_init);
module_exit(lab_os3_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Reports system RAM through /proc/tsulab");