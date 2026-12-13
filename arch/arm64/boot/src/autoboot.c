/* Part of the loader (included by loader.c, not compiled alone): a start with no computer -- what the host sends, read from a partition. */
/* ------------------------------------------------------------------------ */
/* Autoboot (popsicle 2026-12-12)                                           */

/*
 * The phone started from its recovery partition (Power + Volume Up, or "reboot recovery" from Android) with a payload
 * whose entry "autoboot" names partitions ("recovery_a,recovery_b"). The first of them with a bundle at
 * AUTOBOOT_OFFSET gives what a host would have sent over USB, in the same order:
 *
 *   the resident image   as "oem ramdisk" + download   -> the resident area (resident_rd_size)
 *   a whole XNUP payload as "fastboot stage"            -> PAYLOAD_BASE (kernel, root image, boot arguments)
 *
 * each checked against the FNV-1a the bundle's header gives, and then the payload is run as "oem run" runs it. The
 * partition is the boot image (the UEFI, this loader) up to AUTOBOOT_OFFSET and the bundle after it; tools/ios-hyper
 * mkrecovery.py makes the whole file. Read only: nothing is written to the storage here.
 *
 * Volume Down held at the start: no autoboot (USB, as before). Anything wrong with a bundle is said, the next partition
 * is tried, and then the loader goes on as it would have (USB when the payload asks for it) -- a missing or damaged
 * bundle never leaves the phone with nothing.
 */

#define AUTOBOOT_OFFSET   0x00800000ULL         /* 8 MB into the partition: the boot image before it */
#define AUTOBOOT_MAGIC    "IOSHBOOT"
#define AUTOBOOT_CHUNK    (8ULL << 20)

struct autoboot_header {
	char magic[8];                          /* AUTOBOOT_MAGIC */
	uint32_t version;                       /* 1 */
	uint32_t header_size;                   /* sizeof (struct autoboot_header) */
	uint64_t resident_off, resident_size, resident_fnv;     /* offsets from the header's own start */
	uint64_t payload_off, payload_size, payload_fnv;
	char label[64];                         /* what was put in (shown on the screen), text */
	uint64_t header_fnv;                    /* over every byte before this field */
};

/*
 * Volume Down, as the phone's UEFI hands its keys on (Mu-Silicium's keypad: Volume Up / Down = the arrow keys): every
 * key waiting, and those that come in the next 300 ms, read through the console's input protocol. A UEFI without
 * keys says nothing here, and the autoboot goes on.
 */
struct autoboot_key { uint16_t scan; uint16_t unicode; };
struct autoboot_text_in {
	efi_status (EFIAPI *reset)(struct autoboot_text_in *, int);
	efi_status (EFIAPI *read_key_stroke)(struct autoboot_text_in *, struct autoboot_key *);
	void *wait_for_key;
};

static int
volume_down_held(void)
{
	struct autoboot_text_in *in = (struct autoboot_text_in *)ST->con_in;
	struct autoboot_key key;
	int down = 0;

	if (in == NULL || in->read_key_stroke == NULL) {
		return 0;
	}
	for (int i = 0; i < 30; i++) {
		while (!EFI_ERROR(in->read_key_stroke(in, &key))) {
			if (key.scan == 0x0002) {               /* SCAN_DOWN */
				down = 1;
			}
		}
		BS->stall(10000);
	}
	return down;
}

static uint64_t
autoboot_fnv(uint64_t h, const uint8_t *p, uint64_t n)
{
	for (uint64_t i = 0; i < n; i++) {
		h = (h ^ p[i]) * 0x100000001b3ULL;
	}
	return h;
}

/* N bytes of BIO from byte AT (a whole block) into DEST, whole blocks: DEST must have room for N rounded up to one */
static int
autoboot_read(efi_block_io *bio, uint64_t at, uint8_t *dest, uint64_t n)
{
	uint64_t bs = bio->media->block_size, size = (bio->media->last_block + 1) * bs, done = 0;

	n = (n + bs - 1) / bs * bs;
	if (at % bs || at > size || n > size - at) {
		return 0;
	}
	while (done < n) {
		uint64_t k = n - done < AUTOBOOT_CHUNK ? n - done : AUTOBOOT_CHUNK;

		wdt_pet();
		if (EFI_ERROR(bio->read_blocks(bio, bio->media->media_id, (at + done) / bs, k, dest + done))) {
			print("autoboot: read failed at byte %x\n", at + done);
			return 0;
		}
		done += k;
	}
	return 1;
}

/* the bundle of partition NAME into the resident area and PAYLOAD_BASE: 1 when both are there and right */
static int
autoboot_from(const char *name, struct payload_info *pi)
{
	efi_block_io *bio = partition_named(name);
	struct autoboot_header h;
	uint64_t t0 = READ_SYSREG(CNTVCT_EL0), bs, room;

	if (bio == NULL) {
		print("autoboot: no partition %s\n", name);
		return 0;
	}
	bs = bio->media->block_size;
	if (bs == 0 || bs > BLOCK_BUFFER_SIZE || AUTOBOOT_OFFSET % bs || !autoboot_read(bio, AUTOBOOT_OFFSET, block_buffer, bs)) {
		print("autoboot: %s: header not read\n", name);
		return 0;
	}
	memcpy(&h, block_buffer, sizeof(h));
	if (memcmp(h.magic, AUTOBOOT_MAGIC, 8) != 0) {
		print("autoboot: %s holds no bundle\n", name);
		return 0;
	}
	h.label[sizeof(h.label) - 1] = 0;
	if (h.version != 1 || h.header_size != sizeof(h) ||
	    autoboot_fnv(0xcbf29ce484222325ULL, (const uint8_t *)&h, __builtin_offsetof(struct autoboot_header, header_fnv)) !=
	    h.header_fnv) {
		print("autoboot: %s: the bundle's header is damaged (version %d)\n", name, (uint64_t)h.version);
		return 0;
	}
	print("autoboot: %s: %s\n", name, h.label);
	/* the resident image: where "oem ramdisk" puts it, in the window the loader's own payload gives (as "oem dsu load") */
	if (!choose_window(pi) || win_size <= RESIDENT_RD_OFFSET + RESIDENT_RD_RESERVE) {
		print("autoboot: no memory window\n");
		return 0;
	}
	room = win_size - RESIDENT_RD_OFFSET - RESIDENT_RD_RESERVE;
	if (h.resident_size == 0 || h.resident_off % bs || h.payload_off % bs ||
	    (h.resident_size + bs - 1) / bs * bs > room ||
	    h.payload_size < 8 || (h.payload_size + bs - 1) / bs * bs > PAYLOAD_MAX_SIZE) {
		print("autoboot: %s: sizes out of bounds (resident %x, payload %x)\n", name, h.resident_size, h.payload_size);
		return 0;
	}
	resident_rd_size = 0;
	if (!autoboot_read(bio, AUTOBOOT_OFFSET + h.resident_off, (uint8_t *)(win_base + RESIDENT_RD_OFFSET), h.resident_size) ||
	    autoboot_fnv(0xcbf29ce484222325ULL, (const uint8_t *)(win_base + RESIDENT_RD_OFFSET), h.resident_size) !=
	    h.resident_fnv) {
		print("autoboot: %s: the resident image is not right\n", name);
		return 0;
	}
	resident_rd_size = h.resident_size;
	/* the payload over the loader's own (nothing of it is needed any more: the loader runs from its own copy) */
	if (!autoboot_read(bio, AUTOBOOT_OFFSET + h.payload_off, (uint8_t *)PAYLOAD_BASE, h.payload_size) ||
	    autoboot_fnv(0xcbf29ce484222325ULL, (const uint8_t *)PAYLOAD_BASE, h.payload_size) != h.payload_fnv ||
	    ((struct payload_header *)PAYLOAD_BASE)->magic != 0x50554E58) {
		print("autoboot: %s: the payload is not right\n", name);
		((struct payload_header *)PAYLOAD_BASE)->magic = 0;
		resident_rd_size = 0;
		return 0;
	}
	print("autoboot: %s: resident %d + payload %d bytes in %d ms\n", name, h.resident_size, h.payload_size,
	    (READ_SYSREG(CNTVCT_EL0) - t0) / (READ_SYSREG(CNTFRQ_EL0) / 1000));
	return 1;
}

/*
 * (2026-12-12, slot b) payload entry "menu" = "TLMM:GPIO:SECONDS" (hex, decimal, decimal): this loader is the phone's
 * boot menu in slot b. It shows the choice and waits for the power button (SECONDS 0 = as long as it takes): the
 * volume keys move the selection (iOS, HyperOS). HyperOS, and a bundle that is missing or wrong, make boot_X unbootable (slot.c) and reset: the
 * bootloader then starts slot a by itself, and HyperOS's ios-hyper service script makes slot b active again, so the
 * next start shows the menu. iOS marks boot_X successful first, so that its retries are not used up by iOS's restarts.
 */
static const char *menu_slot_part;

/* (ios-hyper 12-13) the run's log into the menu's partition (slot.c menu_keep_log), once iOS is chosen */
static void
menu_keep_hook(const char *text, uint64_t len)
{
	menu_keep_log(menu_slot_part, text, len);
}

static void
menu_to_hyperos(const char *why)
{
	menu_screen_boot();
	print("ios-hyper: %s: HyperOS (Volume Up pin %d lows of %d reads)\n", why, (uint64_t)menu_up_lows, (uint64_t)menu_up_reads);
	flush_log();
	menu_note(menu_slot_part);
	if (menu_slot_part == NULL || !slot_flags(menu_slot_part, SLOT_UNBOOTABLE, SLOT_SUCCESSFUL)) {
		/*
		 * (12-12, owner scared by a menu that sat on the logo for good) no waiting here: restart anyway. The slot
		 * was not marked successful, so the bootloader counts this as a failed start and, after its retries, starts
		 * slot a (HyperOS) by itself.
		 */
		print("ios-hyper: the slot flag was not set: restarting anyway (the bootloader falls back after its retries)\n");
		flush_log();
		BS->stall(3000000);
		reboot();
		return;
	}
	BS->stall(2000000);             /* (the line above stays on the screen a moment) */
	reboot();
}

/*
 * (12-12, owner: "volume up moves the selection up, volume down down, power selects"; Select3.png adds Restart and Shut
 * Down) the menu waits for the power button, as long as it takes (SECONDS 0; a number > 0 = the selected entry starts
 * after that many seconds). Rows top to bottom: 0 HyperOS, 1 iOS, 2 Restart, 3 Shut Down; the selection starts on the
 * top row (owner 12-12) and stops at the ends. The keys come from the phone's UEFI (Qualcomm's ButtonsDxe): Volume Up /
 * Down = the up / down arrows, power = SCAN_SUSPEND as Qualcomm's own boot menu reads it (Mu's own keypad drivers: Enter,
 * long press Esc -- taken too). Every key seen is logged (the note in boot_b).
 * Returns 1 HyperOS, 2 iOS, 3 Restart, 4 Shut Down.
 */
static int
menu_wait(unsigned seconds)
{
	struct autoboot_text_in *in = (struct autoboot_text_in *)ST->con_in;
	struct autoboot_key key;
	int row = 0;                    /* 0 HyperOS, 1 iOS, 2 Restart, 3 Shut Down */
	int os = 1;                     /* the toggles: 0 iOS on, 1 HyperOS on, -1 both off (Restart / Shut Down selected) */
	unsigned keys = 0;

	if (!menu_screen_choice(os, 0)) {
		print("ios-hyper: no framebuffer for the menu screen: text only\n");
	}
	print("\n\n        ios-hyper\n\n        Volume Up / Down : move   Power : confirm\n        (HyperOS, iOS, Restart, Shut Down)\n\n");
	if (in != NULL && in->reset != NULL) {
		in->reset(in, 0);       /* (keys pressed before the menu showed are not choices) */
	}
	for (uint64_t t = 0; seconds == 0 || t < seconds * 50ULL; t++) {
		while (in != NULL && in->read_key_stroke != NULL && !EFI_ERROR(in->read_key_stroke(in, &key))) {
			int was = row;

			if (keys++ < 40) {
				print("ios-hyper: key scan %x char %x\n", (uint64_t)key.scan, (uint64_t)key.unicode);
			}
			if (key.scan == 0x0001 && row > 0) {            /* Volume Up: one row up */
				row--;
			} else if (key.scan == 0x0002 && row < 3) {     /* Volume Down: one row down */
				row++;
			} else if (key.scan == 0x0102 || key.scan == 0x0017 || key.unicode == 0x000d) {
				return row + 1;
			}
			if (row != was) {
				os = row == 0 ? 1 : row == 1 ? 0 : -1;
				menu_screen_select(os, row >= 2 ? row - 1 : 0);
			}
		}
		wdt_pet();
		BS->stall(20000);
	}
	return row + 1;
}

/*
 * Restart / Shut Down from the menu (12-12): slot b marked successful first (not unbootable), so the bootloader neither
 * counts this as a failed start nor falls back to HyperOS -- the next start shows the menu again.
 */
static void
menu_power(int off)
{
	if (off) {
		menu_screen_black();
	} else {
		menu_screen_boot();
	}
	print("ios-hyper: %s\n", off ? "Shut Down" : "Restart");
	if (menu_slot_part != NULL) {
		slot_flags(menu_slot_part, SLOT_SUCCESSFUL, SLOT_UNBOOTABLE);
	}
	flush_log();
	menu_note(menu_slot_part);
	BS->stall(500000);
	ST->rt->reset_system(off ? 2 /* EfiResetShutdown */ : 0 /* EfiResetCold */, 0, 0, NULL);
	print("ios-hyper: the firmware did not %s: back to the menu\n", off ? "power off" : "restart");
}

static void
menu_parse(const char *m)
{
	uint64_t v;
	const char *c = m;

	if (!number_given(&c, 16, &menu_tlmm) || *c != ':') {
		menu_tlmm = 0;
		return;
	}
	c++;
	menu_gpio = number_given(&c, 10, &v) && v < 256 ? (unsigned)v : 0;
	if (*c == ':') {
		c++;
		menu_seconds = number_given(&c, 10, &v) && v <= 30 ? (unsigned)v : 0;
	}
	if (menu_gpio == 0) {
		menu_tlmm = 0;
	}
}


/*
 * (12-12) the RELEASE build of the phone's UEFI (no debug log painted on the screen) does not connect the storage's
 * partitions before a boot option asks: "autoboot: no partition boot_b" on its first try. Every handle connected,
 * drivers recursively (the shell's "connect -r"), when the partition is not there yet.
 */
static void
connect_everything(void)
{
	typedef efi_status (EFIAPI *connect_fn)(efi_handle, efi_handle *, void *, uint8_t);
	efi_handle *handles;
	uint64_t count, t0 = READ_SYSREG(CNTVCT_EL0);

	if (BS->connect_controller == NULL ||
	    EFI_ERROR(BS->locate_handle_buffer(0 /* AllHandles */, NULL, NULL, &count, &handles))) {
		print("ios-hyper: the handles could not be listed\n");
		return;
	}
	for (uint64_t i = 0; i < count; i++) {
		((connect_fn)BS->connect_controller)(handles[i], NULL, NULL, 1);
		wdt_pet();
	}
	BS->free_pool(handles);
	print("ios-hyper: %d handles connected (%d ms)\n", count,
	    (READ_SYSREG(CNTVCT_EL0) - t0) * 1000 / READ_SYSREG(CNTFRQ_EL0));
}

/* 1 when a bundle was loaded and its payload is ready for run_kernel() */
static int
autoboot(struct payload_info *pi)
{
	char name[40], first[40];
	const char *p = pi->autoboot;

	first[0] = 0;
	if (pi->menu != NULL) {
		menu_seconds = 0;
		menu_parse(pi->menu);
		{
			unsigned k = 0;

			while (p[k] != 0 && p[k] != ',' && k + 1 < sizeof(first)) {
				first[k] = p[k];
				k++;
			}
			first[k] = 0;
			menu_slot_part = first;
		}
		print("ios-hyper boot menu (%s): Volume Up pin %s\n", first, menu_tlmm ? "read" : "not given");
		if (partition_named(first) == NULL) {
			print("ios-hyper: no partition %s yet: connecting the UEFI's drivers\n", first);
			connect_everything();
			print("ios-hyper: partition %s %s\n", first, partition_named(first) != NULL ? "found" : "STILL MISSING");
		}

		int chosen = 0;

		if (menu_next_ios(first)) {
			print("ios-hyper: Restart to iOS (asked for in HyperOS): no menu\n");
			menu_screen_boot();
			chosen = 1;
		}
		while (!chosen) {
			switch (menu_wait(menu_seconds)) {
			case 1:
				menu_to_hyperos("HyperOS chosen");
				return 0;
			case 2:
				print("ios-hyper: iOS chosen\n");
				menu_screen_boot();
				chosen = 1;
				break;
			case 3:
				menu_power(0);          /* (returns only when the firmware could not: the menu again) */
				break;
			case 4:
				menu_power(1);
				break;
			default:
				chosen = 1;
				break;
			}
		}
	} else if (volume_down_held()) {
		print("autoboot: Volume Down held: not started (USB)\n");
		return 0;
	}
	while (*p != 0) {
		unsigned k = 0;

		while (*p != 0 && *p != ',' && k + 1 < sizeof(name)) {
			name[k++] = *p++;
		}
		name[k] = 0;
		while (*p == ',') {
			p++;
		}
		if (k > 0 && autoboot_from(name, pi)) {
			if (pi->menu != NULL) {
				/* (successful before the run: iOS's own restarts come back here, not to HyperOS) */
				slot_flags(first, SLOT_SUCCESSFUL, SLOT_UNBOOTABLE);
				print("ios-hyper: iOS (Volume Up pin %d lows of %d reads)\n", (uint64_t)menu_up_lows, (uint64_t)menu_up_reads);
				menu_note(first);
				log_keep_hook = menu_keep_hook;      /* (the loader's log at the jump, the kernel's if it comes back: 93 MiB) */
			}
			return 1;
		}
	}
	if (pi->menu != NULL) {
		print("ios-hyper: no iOS bundle that is right\n");
		menu_screen_line(&art_no_ios);
		BS->stall(3000000);
		menu_to_hyperos("no bundle");
	}
	return 0;
}
