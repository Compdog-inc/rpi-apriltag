---
title: "Install GoatVision on Orange Pi"
description: Flash a microSD card and start GoatVision without building it yourself.
group: Start here
order: 1
---

# Install GoatVision on Orange Pi Zero 2W

You do not need to compile GoatVision to use it. You need a GoatVision `.img.xz` file, a microSD card, and a computer with a card reader. If you do not have the image yet, ask the person who builds your team’s images for it, or follow the [Orange Pi image tool guide](./developer/image-tool) to create one.

## 1. Get Raspberry Pi Imager

Download and install [Raspberry Pi Imager](https://www.raspberrypi.com/software/) on Windows, macOS or Linux. It can write the GoatVision image to a microSD card even though the board is an Orange Pi Zero 2W.

![Raspberry Pi Imager download page with the operating-system download choices highlighted](./images/imager-download.png)

## 2. Choose the image

Open Raspberry Pi Imager. Choose **Choose OS** (or **Choose Device/OS**, depending on version), then **Use custom**. Select the GoatVision `.img.xz` file. Do not extract it first; Imager can read the compressed file directly.

![Raspberry Pi Imager with Use custom selected and a GoatVision .img.xz file highlighted](./images/imager-custom-image.png)

## 3. Choose the microSD card

Select **Choose Storage** and choose the microSD card you inserted. Double-check its capacity and name. Writing erases the selected card, so do not choose your computer’s drive or another card with important data.

![Raspberry Pi Imager storage selection showing the microSD card and its capacity](./images/imager-storage.png)

## 4. Write and verify

Select **Write** and confirm that you want to erase the selected card. If Imager asks about custom OS settings, you can choose not to apply them unless your team gave you specific instructions. Wait for writing and verification to finish, then safely eject the card.

![Raspberry Pi Imager showing writing and verification progress](./images/imager-write.png)

## 5. Boot and connect

Insert the card into the Orange Pi Zero 2W, connect power, and give it time for its first boot. Connect your computer to the device’s network and open `http://<device>:5800/dashboard`. If your team supplied a device address or access-point name, use that; otherwise check the device’s network connection or ask the person who configured it.

![Orange Pi Zero 2W with the microSD card inserted and power connected](./images/orangepi-boot.png)

## 6. Confirm GoatVision

Once Dashboard opens, go to [Camera matching](./matching), activate a connected camera, and return to Dashboard to check its preview. If it does not appear, verify USB power/data and try [Troubleshooting](./troubleshooting).

Keep radio enabled defaults to on for development. Before competition, turn it off and verify the physical kill switch; see [Settings and maintenance](./settings).
