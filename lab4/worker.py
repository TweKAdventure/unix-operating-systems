"""Analyze text received through RabbitMQ and send the result back."""

from collections import Counter
import json
import logging
import re
from socket import gethostname
from time import sleep
import unicodedata

import pika

from messaging import MAX_TEXT_LENGTH, TASK_QUEUE, connect, declare_tasks, encode

WORKER_ID = gethostname()
WORDS = re.compile(r"[^\W\d_]+(?:[-’'][^\W\d_]+)*")
LOG = logging.getLogger(__name__)


def analyze_text(text):
    normalized = unicodedata.normalize("NFC", text).casefold()
    counts = Counter(match.group() for match in WORDS.finditer(normalized))
    top = sorted(counts.items(), key=lambda item: (-item[1], item[0]))[:5]
    return {
        "characters": len(text),
        "words": counts.total(),
        "unique_words": len(counts),
        "top_words": [{"word": word, "count": count} for word, count in top],
        "worker": WORKER_ID,
    }


def on_task(channel, method, properties, body):
    try:
        payload = json.loads(body)
        text = payload.get("text") if isinstance(payload, dict) else None
        if not isinstance(text, str) or not text.strip() or len(text) > MAX_TEXT_LENGTH:
            raise ValueError("invalid text")
        text.encode("utf-8")
        if not properties.reply_to or not properties.correlation_id:
            raise ValueError("missing reply metadata")
    except ValueError as error:
        LOG.warning("Discarded invalid task: %s", error)
        channel.basic_reject(method.delivery_tag, requeue=False)
        return

    try:
        channel.basic_publish(
            exchange="",
            routing_key=properties.reply_to,
            body=encode(analyze_text(text)),
            properties=pika.BasicProperties(
                content_type="application/json", correlation_id=properties.correlation_id
            ),
            mandatory=True,
        )
    except pika.exceptions.UnroutableError:
        LOG.info("Requester disconnected: %s", properties.correlation_id)
    else:
        LOG.info("Processed %s by %s", properties.correlation_id, WORKER_ID)

    channel.basic_ack(method.delivery_tag)


def main():
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(message)s")
    logging.getLogger("pika").setLevel(logging.WARNING)
    while True:
        try:
            with connect() as connection:
                channel = connection.channel()
                declare_tasks(channel)
                channel.confirm_delivery()
                channel.basic_qos(prefetch_count=1)
                channel.basic_consume(TASK_QUEUE, on_task, auto_ack=False)
                LOG.info("Worker %s is ready", WORKER_ID)
                channel.start_consuming()
        except pika.exceptions.AMQPError as error:
            LOG.warning("AMQP connection interrupted: %s. Retrying in 2 seconds.", error)
            sleep(2)


if __name__ == "__main__":
    main()
