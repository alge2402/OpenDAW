# 08 Mixer and automation

[Previous](07-instruments-and-plugins.md) · [Contents](README.md) · [Next](09-audio-recording.md) · [Deutsch](../DE/08-mixer-und-automation.md)

## Mixing and routing

![Mixer with a submix and the master](../assets/mixer.png)

| Control | Effect |
| --- | --- |
| Volume | Changes the channel level. Double-click a mixer fader to reset it to 0 dB. You can enter the numeric value in the mixer. |
| Pan | Left to right, with 0 in the centre. Double-click to centre the control. |
| Mute and solo | **M** mutes the channel. **S** selects it for solo playback. Check active solo and mute states when monitoring or exporting. |
| Submix | Assigned channels sum into the group channel. Its fader and inserts affect the group. The master processes the sum. |
| Meters | Peak shows the highest levels, and RMS describes an average level. Mixer meters are post-fader. |

## Drawing and writing automation

1. Select a channel and choose **View → Edit Track Automation**. Choose **Volume**, Pan, **Mute**, or an available plugin automation lane.
2. Double-click the lane to add a point. Drag it to adjust time and value. Select a segment to choose one of the available curve shapes. Mute is a discrete switch value.
3. Enable the curve and set the channel to **Read**. Playback follows the curve. **Off** uses the base values. Lane visibility and curve activation are separate.
4. Set **Write** and start the transport. Deliberately move a supported control. Finish the gesture and inspect the written points. Switch to **Read** to play the curve. Solo is not a writable automation parameter.

![Automation curve from OpenDAW 1.0.1 QA](../assets/automation.png)

## Cluster faders

On the master, the cluster track fader changes the signal path of the linked return. The worker mixes its own tracks into the assigned bus. Individual worker controls are available in the authorized host context. Before editing, check whether you are looking at the master return or the worker mixer. The [cluster workflow](11-cluster.md) describes Live and Render playback.

[Previous](07-instruments-and-plugins.md) · [Contents](README.md) · [Next](09-audio-recording.md) · [Deutsch](../DE/08-mixer-und-automation.md)
