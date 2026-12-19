package android.content;

/** Quest Emulator's host context delivers broadcasts through BroadcastReceiver's package-private entry. */
public final class QuestEmulatorReceivers {
  private QuestEmulatorReceivers() {}

  public static void deliver(BroadcastReceiver receiver, Context context, Intent intent) {
    receiver.questemulatorDeliver(context, intent);
  }
}
