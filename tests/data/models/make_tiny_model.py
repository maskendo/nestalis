# A tiny llama model with random weights (about 100 KB), to test that Nestalis runs llama.cpp end to
# end: loading, the chat template, the grammar of the answers, stopping. It knows nothing: its
# answers are noise in the right form. Needs numpy and gguf-py (from llama.cpp).
#   PYTHONPATH=llama.cpp/gguf-py python3 make_tiny_model.py tiny-random.gguf
import sys
import numpy as np
import gguf

out = sys.argv[1] if len(sys.argv) > 1 else "tiny-random.gguf"
rng = np.random.default_rng(1)
n_embd, n_layer, n_head, n_ff, n_ctx = 32, 2, 4, 64, 4096

# Vocabulary: <unk>, <s>, </s>, the 256 bytes (any text can be written), and a few pieces.
tokens = [b"<unk>", b"<s>", b"</s>"] + [("<0x%02X>" % b).encode() for b in range(256)]
types = [gguf.TokenType.UNKNOWN, gguf.TokenType.CONTROL, gguf.TokenType.CONTROL] + [gguf.TokenType.BYTE] * 256
for piece in ["▁", "▁the", "\"", "{", "}", ":", ",", "M", "G", "0", "1", "4", "▁\"", "quote", "page", "value", "null"]:
    tokens.append(piece.encode())
    types.append(gguf.TokenType.NORMAL)
scores = [0.0] * len(tokens)
n_vocab = len(tokens)

w = gguf.GGUFWriter(out, "llama")
w.add_name("Nestalis tiny random test model")
w.add_context_length(n_ctx)
w.add_embedding_length(n_embd)
w.add_block_count(n_layer)
w.add_feed_forward_length(n_ff)
w.add_head_count(n_head)
w.add_head_count_kv(n_head)
w.add_rope_dimension_count(n_embd // n_head)
w.add_layer_norm_rms_eps(1e-5)
w.add_file_type(gguf.LlamaFileType.ALL_F32)
w.add_tokenizer_model("llama")
w.add_token_list(tokens)
w.add_token_scores(scores)
w.add_token_types(types)
w.add_bos_token_id(1)
w.add_eos_token_id(2)
w.add_unk_token_id(0)
w.add_add_bos_token(True)
w.add_chat_template("{% for m in messages %}<|im_start|>{{ m['role'] }}\n{{ m['content'] }}<|im_end|>\n{% endfor %}{% if add_generation_prompt %}<|im_start|>assistant\n{% endif %}")

def t(name, *shape):
    w.add_tensor(name, (rng.standard_normal(shape) * 0.2).astype(np.float32))

t("token_embd.weight", n_vocab, n_embd)
w.add_tensor("output_norm.weight", np.ones(n_embd, dtype=np.float32))
t("output.weight", n_vocab, n_embd)
for i in range(n_layer):
    w.add_tensor(f"blk.{i}.attn_norm.weight", np.ones(n_embd, dtype=np.float32))
    t(f"blk.{i}.attn_q.weight", n_embd, n_embd)
    t(f"blk.{i}.attn_k.weight", n_embd, n_embd)
    t(f"blk.{i}.attn_v.weight", n_embd, n_embd)
    t(f"blk.{i}.attn_output.weight", n_embd, n_embd)
    w.add_tensor(f"blk.{i}.ffn_norm.weight", np.ones(n_embd, dtype=np.float32))
    t(f"blk.{i}.ffn_gate.weight", n_ff, n_embd)
    t(f"blk.{i}.ffn_up.weight", n_ff, n_embd)
    t(f"blk.{i}.ffn_down.weight", n_embd, n_ff)
w.write_header_to_file()
w.write_kv_data_to_file()
w.write_tensors_to_file()
w.close()
print(out, n_vocab, "tokens")
