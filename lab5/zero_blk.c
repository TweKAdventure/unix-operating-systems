#include <linux/bio.h>
#include <linux/blkdev.h>
#include <linux/highmem.h>
#include <linux/module.h>
#include <linux/numa.h>
#include <linux/sizes.h>
#include <linux/string.h>

#define DEVICE_NAME "zero_blk"
#define DISK_SECTORS (SZ_16M >> SECTOR_SHIFT)

static struct gendisk *zero_disk;

static void zero_submit_bio(struct bio *bio)
{
	struct bio_vec segment;
	struct bvec_iter iter;

	if (bio_op(bio) != REQ_OP_READ) {
		bio->bi_status = BLK_STS_NOTSUPP;
		bio_endio(bio);
		return;
	}

	bio_for_each_segment(segment, bio, iter) {
		void *buffer = bvec_kmap_local(&segment);

		memset(buffer, 0, segment.bv_len);
		kunmap_local(buffer);
		flush_dcache_page(segment.bv_page);
	}

	bio_endio(bio);
}

static const struct block_device_operations zero_ops = {
	.owner = THIS_MODULE,
	.submit_bio = zero_submit_bio,
};

static int __init zero_init(void)
{
	struct queue_limits limits = {
		.logical_block_size = SECTOR_SIZE,
		.physical_block_size = SECTOR_SIZE,
	};
	struct gendisk *disk;
	int ret;

	disk = blk_alloc_disk(&limits, NUMA_NO_NODE);
	if (IS_ERR(disk))
		return PTR_ERR(disk);

	disk->fops = &zero_ops;
	disk->flags |= GENHD_FL_NO_PART;
	strscpy(disk->disk_name, DEVICE_NAME, sizeof(disk->disk_name));
	set_capacity(disk, DISK_SECTORS);
	set_disk_ro(disk, true);

	ret = add_disk(disk);
	if (ret) {
		put_disk(disk);
		return ret;
	}

	zero_disk = disk;
	return 0;
}

static void __exit zero_exit(void)
{
	del_gendisk(zero_disk);
	put_disk(zero_disk);
}

module_init(zero_init);
module_exit(zero_exit);

MODULE_LICENSE("GPL");