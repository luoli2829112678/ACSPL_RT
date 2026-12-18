! STRING 拼接与比较：head + tail 得到 Ready。
STRING text(16), head(8) = "Re", tail(8) = "ady"
INT ready, different
text = head + tail
ready = (text = "Ready")
different = (text <> "Ready")
STOP
