# ProjectMessagingAsync

Opt-in Game and PIE transport for [ProjectMessaging](../../Foundation/ProjectMessaging/README.md).
The world's adapter registers one private Epic route and retires it with the
world subsystem. All publishers and subscribers use the Foundation API.

The adapter coalesces pending notices by topic, subject, and exact reflected
payload type. It keeps the highest revision for each group. It bounds the pending
message count and submissions to Epic per tick. The public publish result
exposes backpressure so a domain can reconcile from its own snapshot. The Editor
integration test plugin opts into this adapter through its plugin descriptor.
