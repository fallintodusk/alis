# ProjectMessaging

Public world-scoped notification API for Game and PIE worlds. Consumers use
`UProjectMessagingSubsystem` on the world they own. The API builds with Engine
modules alone. Select a transport in the target composition.

- Commit domain state before publishing on the Game Thread. Publish returns a
  distinct result for missing transport, no matching subscriber, and backpressure.
- Subscribe by exact topic and reflected value type. Subscriptions belong to one
  world and unsubscribe takes effect before another callback can start.
- Carry a stable subject ID and increasing owner revision. Reconcile from the
  owner's snapshot when joining and recover from gaps or backpressure through
  the owner. Notifications carry no durable history.

The provider registration and delivery route are also world-scoped. The
[Unreal async adapter](../../Systems/ProjectMessagingAsync/README.md) is one
provider. The cross-plugin proof is `Project.Messaging.World.Contract`.
