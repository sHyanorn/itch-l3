"""The SHA-256s of T3 for each synthetic day: the decompressed stream, the report of check without
file and input_bytes, and the rows of the book. T5 checks them against the itchl3 program."""

EXPECTED = {
    "synth": {
        "stream": "9266296a667f772f05058329a37da4b6db493bfa88001fec066b62c062c7feec",
        "report": "ded4eb466b8e7921d31d3beb7851ad1459c8844b98097a4d09f5f7f67b6fbde6",
        "rows": "b89bff0d842dd81c07f8f9264ad7984de28263849a1d5e5bb8fc1121e6a19c08",
    },
    "synth_crossed": {
        "stream": "78e9dd4f025a55e13566fe9fc81924e323ce6796453645ac3792e4b1f394b33f",
        "report": "fa1eccfbaf9126d810b008297a03c1f782c8468b87893cbc89f97ae0accf0579",
        "rows": "37f13a85a80756db75c43fca072abf9f07a8f0f2a6e97df84558b02b85d6776a",
    },
    "a1": {
        "stream": "c134f38ccc2ac24aa3c0531064871941c905a35e12d641a965b56998db3af386",
        "report": "9b8d7c64a97aee06e008985651eec11ddcfb7aa41e189c886ab3add56e4c0005",
        "rows": "334c17148862eb6e727c2558d85066c94a73d24d6ee4e838635627da1eb0812f",
    },
    "o": {
        "stream": "cac602fec8a65cb5bb38d6e5482457628cab990bbc1fb60377e269636d9ff2cd",
        "report": "18f9f52b21dbb0ce4efb3c810d77cf79f4f9c29a623d37ce1486ef80f5935e3c",
        "rows": "0ffa6057bee04c488092ae6bea98945ead8846f8605077be24127014334440f9",
    },
}
