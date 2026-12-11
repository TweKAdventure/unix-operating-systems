"""AMQP settings shared by the API and workers."""

import json
import os

import pika

TASK_QUEUE = "text.analysis"
MAX_TEXT_LENGTH = 100_000
REPLY_TIMEOUT = 15


def connect():
    settings = pika.URLParameters(os.environ["AMQP_URL"])
    settings.connection_attempts = 1
    settings.socket_timeout = 3
    settings.stack_timeout = 5
    settings.blocked_connection_timeout = 5
    settings.heartbeat = 10
    return pika.BlockingConnection(settings)


def declare_tasks(channel):
    return channel.queue_declare(queue=TASK_QUEUE, durable=True)


def encode(data):
    return json.dumps(data, ensure_ascii=False).encode("utf-8")
