set nocompatible
set nomore
set noswapfile
set shiftwidth=3 tabstop=6 noexpandtab
if !empty($ICL_PDL_FALLBACK_FIRST)
  autocmd FileType pdl if empty(globpath(&runtimepath, 'syntax/pdl.vim')) | setlocal syntax=tcl | endif
endif
if empty($ICL_PDL_PLUG)
  execute 'set runtimepath^=' . fnameescape($ICL_PDL_PLUGIN)
  filetype plugin on
else
  execute 'source ' . fnameescape($ICL_PDL_PLUG)
  call plug#begin($ICL_PDL_TEMP . '/plugged')
  execute "Plug " . string($ICL_PDL_PLUGIN) . ", {'for': ['icl', 'pdl']}"
  call plug#end()
  if !empty($ICL_PDL_INSTALL)
    PlugInstall --sync
    call plug#end()
  endif
endif
syntax enable
" Match the toolset installer's fallback without masking this plugin.
if empty($ICL_PDL_FALLBACK_FIRST)
  autocmd FileType pdl if empty(globpath(&runtimepath, 'syntax/pdl.vim')) | setlocal syntax=tcl | endif
endif
highlight link iclTypeName Special

function! CheckGroup(line, word, group) abort
  let column = stridx(getline(a:line), a:word) + 1
  call assert_true(column > 0, a:word . ' exists')
  call assert_equal(a:group, synIDattr(synID(a:line, column, 1), 'name'), a:word)
endfunction

" PDL must load first too, without an earlier ICL buffer initializing the plugin.
execute 'edit ' . fnameescape($ICL_PDL_TEMP . '/example.pdl')
call assert_equal('pdl', &filetype)
call assert_equal('pdl', &syntax)
call assert_equal('pdl', get(b:, 'current_syntax', ''))
call assert_equal('# %s', &commentstring)
" The iRead option here is a highlighting probe, not a syntax-validity claim.
call setline(1, ['iWrite r 0xAA', 'set s "[iCall ns::proc]"',
      \ 'set s "[iRead r 0xAA -hex]"',
      \ 'set data "[iPDLLevel 1 -version STD_1687_2014]"',
      \ 'iNote "STD_1687_2014"',
      \ 'set data "[iNote "STD_1687_2014"]"'])
call CheckGroup(1, 'iWrite', 'pdlCommand')
call CheckGroup(2, 'ns::proc', 'pdlProcedure')
call CheckGroup(3, '-hex', 'pdlOption')
call CheckGroup(4, '-version', 'pdlOption')
call CheckGroup(4, 'STD_1687_2014', 'pdlConstant')
call CheckGroup(5, 'STD_1687_2014', 'tclString')
call CheckGroup(6, 'STD_1687_2014', 'tclString')
" Editing word boundaries must not hide command separators or indices.
setlocal iskeyword+=59,58,46
call setline(1, 'iApply; iRead port[7:0] 0xAB;')
call CheckGroup(1, 'iApply', 'pdlCommand')
call CheckGroup(1, '7:', 'tclNumber')
call CheckGroup(1, '0xAB', 'pdlNumber')
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/example.icl')
call assert_equal('icl', &filetype, 'override builtin Clean association')
call assert_equal('icl', get(b:, 'current_syntax', ''))
setlocal iskeyword+=.,:,-
call setline(1, 'Instance x Of ns::Module; Alias a=b.c[7:0]; Parameter n=$width-1;')
call CheckGroup(1, 'ns::Module', 'iclTypeName')
call CheckGroup(1, 'Module', 'iclTypeName')
call CheckGroup(1, 'b.c', 'iclName')
call CheckGroup(1, 'c[', 'iclName')
call CheckGroup(1, '7:', 'iclNumber')
call CheckGroup(1, '1;', 'iclNumber')
setlocal iskeyword<
call setline(1, ['Module DataOutPort {',
      \ '  DataOutPort result[7:0] { Source reg; }',
      \ "  ScanRegister reg[7:0] { ResetValue 8'hA5; }",
      \ '  Parameter width = $WIDTH;',
      \ '  Attribute note = "iWrite // Module";',
      \ '  // Module iWrite TODO',
      \ '  /* DataOutPort',
      \ '     iProc */',
      \ '  Instance child Of ns::Leaf;',
      \ '  Enum mode { Ready = 1; }',
      \ '  iWrite x 0xAA;',
      \ '}'])
call CheckGroup(1, 'Module', 'iclTypeKeyword')
call CheckGroup(1, 'DataOutPort', 'iclTypeName')
call assert_equal('Special', synIDattr(synIDtrans(synID(1, 8, 1)), 'name'))
call CheckGroup(2, 'DataOutPort', 'iclPort')
call CheckGroup(2, 'result', 'iclName')
call CheckGroup(3, "8'hA5", 'iclNumber')
call CheckGroup(4, '$WIDTH', 'iclParameter')
call CheckGroup(5, 'iWrite', 'iclString')
call CheckGroup(6, 'Module', 'iclLineComment')
call CheckGroup(6, 'TODO', 'iclTodo')
call CheckGroup(8, 'iProc', 'iclBlockComment')
call CheckGroup(9, 'ns::Leaf', 'iclTypeName')
call CheckGroup(10, 'mode', 'iclTypeName')
call setline(13, 'ActivePolarity High; LaunchEdge Rising; AccessLink a of Generic {}')
call CheckGroup(13, 'High', 'iclConstant')
call CheckGroup(13, 'Rising', 'iclConstant')
call CheckGroup(13, 'Generic', 'iclConstant')
call CheckGroup(11, 'iWrite', '')
call CheckGroup(11, '0xAA', '')
call assert_equal('// %s', &commentstring)
call assert_equal([3, 6, 0], [&shiftwidth, &tabstop, &expandtab])
let icl_comments = &comments
execute b:undo_ftplugin
call assert_equal(&g:comments, &comments)

call setline(1, ['Instance u Of ::Leaf;', 'Instance x Of Generic;',
      \ 'AccessLink tap Of Generic {}', 'AccessLink al Of STD_1149_1_2001 {}'])
call CheckGroup(1, '::Leaf', 'iclTypeName')
call CheckGroup(1, 'Leaf', 'iclTypeName')
call CheckGroup(2, 'Generic', 'iclTypeName')
call CheckGroup(3, 'Of', 'iclTypeReference')
call CheckGroup(3, 'Generic', 'iclConstant')
call CheckGroup(4, 'STD_1149_1_2001', 'iclConstant')

call setline(1, ['Module /* first */ // second', '  /* third */ DataOutPort {',
      \ 'ScanInPort // input', '  Source;', 'Instance /* child */ u Of /* type */ ::M;',
      \ 'AccessLink /* name */ tap /* link */ Of /* protocol */ Generic {}'])
call CheckGroup(1, 'first', 'iclBlockComment')
call CheckGroup(1, 'second', 'iclLineComment')
call CheckGroup(2, 'DataOutPort', 'iclTypeName')
call CheckGroup(3, 'input', 'iclLineComment')
call CheckGroup(4, 'Source', 'iclName')
call CheckGroup(5, 'u Of', 'iclName')
call CheckGroup(5, '::M', 'iclTypeName')
call CheckGroup(6, 'Of', 'iclTypeReference')
call CheckGroup(6, 'Generic', 'iclConstant')

call setline(1, ['Source Source;', 'CaptureSource /* data */ Module;',
      \ "Source 1'b0;", 'ScanInSource $pin;'])
call CheckGroup(1, 'Source Source', 'iclProperty')
call CheckGroup(1, 'Source;', 'iclName')
call CheckGroup(2, 'Module', 'iclName')
call CheckGroup(3, "1'b0", 'iclNumber')
call CheckGroup(4, '$pin', 'iclParameter')

call setline(1, ['ReadCallBack M read_proc <D> <R>;', 'Attribute tag = "<D>"; // <R>'])
for token in ['<D>', 'D>', '<R>', 'R>', '>;']
  call CheckGroup(1, token, 'iclConstant')
endfor
call CheckGroup(2, '<D>', 'iclString')
call CheckGroup(2, '<R>', 'iclLineComment')

call setline(1, ['Period 10 ns;', 'Period 10 /* delay */ ps;', 'DataInPort ns;'])
call CheckGroup(1, 'ns', 'iclNumber')
call CheckGroup(2, 'ps', 'iclNumber')
call CheckGroup(2, 'delay', 'iclBlockComment')
call CheckGroup(3, 'ns', 'iclName')

" Tessent Shell 2023.4 adds two port functions to the IEEE declarations.
call setline(1, ['DataInOutPort /* SPIO */ Module { Source u.DataInOutPort; }',
      \ 'IRSelectPort // selector', '  ScanMux { Attribute IRSelectPort; }',
      \ 'DataInoutPort a; IRSelectPortExtra b;', 'ToIRSelectPort IRSelectPort;'])
call CheckGroup(1, 'DataInOutPort', 'iclPort')
call CheckGroup(1, 'SPIO', 'iclBlockComment')
call CheckGroup(1, 'Module', 'iclName')
call CheckGroup(1, 'Source', 'iclProperty')
call CheckGroup(1, 'DataInOutPort;', 'iclName')
call CheckGroup(2, 'IRSelectPort', 'iclPort')
call CheckGroup(3, 'ScanMux', 'iclName')
call CheckGroup(3, 'IRSelectPort', 'iclName')
call CheckGroup(4, 'DataInoutPort', '')
call CheckGroup(4, 'IRSelectPortExtra', '')
call CheckGroup(5, 'ToIRSelectPort', 'iclPort')
call CheckGroup(5, 'IRSelectPort;', 'iclName')

call setline(1, ['LogicSignal s { a ? vec[7:0] : b; }', 'LogicSignal t { a?b:c; }',
      \ 'Instance u Of ns::Leaf;', 'Attribute tag = "a ? b : c";'])
call CheckGroup(1, '?', 'iclOperator')
call CheckGroup(1, ':0', '')
call CheckGroup(1, ': b', 'iclOperator')
call CheckGroup(2, ':c', 'iclOperator')
call CheckGroup(3, '::Leaf', 'iclTypeName')
call CheckGroup(4, '?', 'iclString')

call setline(1, ['Instance p1 of SRegP1;', 'Attribute of = 1;',
      \ 'Instance /* note */ of /* gap */ of /* type */ Generic;',
      \ 'AccessLink a of Generic {}', 'Source of;'])
call CheckGroup(1, 'p1', 'iclName')
call CheckGroup(1, 'of', 'iclTypeReference')
call CheckGroup(1, 'SRegP1', 'iclTypeName')
call CheckGroup(2, 'of', 'iclName')
call CheckGroup(3, 'of /* gap', 'iclName')
call CheckGroup(3, 'Generic', 'iclTypeName')
call CheckGroup(4, 'Generic', 'iclConstant')
call CheckGroup(5, 'of', 'iclName')

" Origen strings yield to IEEE based literals outside include paths.
call setline(1, ["#include 'file.icl'", "Attribute label = 'hello // Module';",
      \ "Parameter x = 'hA5, 'b01; Parameter y = 4'd7;",
      \ "Attribute a = 'unfinished;", 'Module Next {}'])
call CheckGroup(1, 'file.icl', 'iclString')
call CheckGroup(2, 'hello', 'iclString')
call CheckGroup(2, 'Module', 'iclString')
call CheckGroup(3, "'hA5", 'iclNumber')
call CheckGroup(3, "'b01", 'iclNumber')
call CheckGroup(3, "4'd7", 'iclNumber')
call CheckGroup(5, 'Next', 'iclTypeName')

call setline(1, ["Attribute x = 'hA5'; Parameter y = 8'hFF;",
      \ "Attribute a = 'unfinished; Parameter p = 4'd7;"])
call CheckGroup(1, 'Parameter', 'iclDeclaration')
call CheckGroup(1, "8'hFF", 'iclNumber')
call CheckGroup(2, 'Parameter', 'iclDeclaration')
call CheckGroup(2, "4'd7", 'iclNumber')

" A base-like prefix in an Origen string must not expose comment delimiters.
call setline(1, ["Attribute a = 'hA5.icl // Module'; Module Next {}",
      \ "Attribute b = 'd12#tag /*'; Parameter P = 'hF;",
      \ "Attribute c = 'b01'; Parameter Q = 'b01/* ok */;",
      \ "Parameter R = 'hA5 + 'd1; Attribute d = 'plain';",
      \ "Attribute e = 'hA5-other // Module'; Module Visible {}",
      \ "Attribute f = 'd12/folder // Module'; Module After {}",
      \ "Parameter S = 'hFF// comment", '  ;'])
call CheckGroup(1, 'hA5', 'iclString')
call CheckGroup(1, '//', 'iclString')
call CheckGroup(1, 'Next', 'iclTypeName')
call CheckGroup(2, '/*', 'iclString')
call CheckGroup(2, 'hF', 'iclNumber')
call CheckGroup(3, "'b01'", 'iclString')
call CheckGroup(3, 'b01/*', 'iclNumber')
call CheckGroup(3, 'ok', 'iclBlockComment')
call CheckGroup(4, 'hA5', 'iclNumber')
call CheckGroup(4, 'd1', 'iclNumber')
call CheckGroup(4, 'plain', 'iclString')
call CheckGroup(5, 'other', 'iclString')
call CheckGroup(5, 'Visible', 'iclTypeName')
call CheckGroup(6, 'folder', 'iclString')
call CheckGroup(6, 'After', 'iclTypeName')
call CheckGroup(7, 'hFF', 'iclNumber')
call CheckGroup(7, 'comment', 'iclLineComment')

" Origen labels can start with a radix and digits followed by another word.
call setline(1, ["Attribute a = 'hA5 status // Module'; Module Source {}",
      \ "Attribute b = 'B01\t  Port /*'; DataInPort Module;",
      \ "Attribute c = 'd 12", "  mode // Port'; Module Visible {}",
      \ "Parameter P = 'hA5   // Module", "  , 'b01 /* Port */;",
      \ "ReadCallBack Module Port 'd12 3 'hF <R>;",
      \ "Parameter Q = $W'hF  + 'b1; Module Next {}"])
call CheckGroup(1, 'hA5', 'iclString')
call CheckGroup(1, '//', 'iclString')
call CheckGroup(1, 'Source', 'iclTypeName')
call CheckGroup(2, '/*', 'iclString')
call CheckGroup(2, 'Module', 'iclName')
call CheckGroup(3, '12', 'iclString')
call CheckGroup(4, 'Port', 'iclString')
call CheckGroup(4, 'Visible', 'iclTypeName')
call CheckGroup(5, 'hA5', 'iclNumber')
call CheckGroup(5, 'Module', 'iclLineComment')
call CheckGroup(6, 'b01', 'iclNumber')
call CheckGroup(6, 'Port', 'iclBlockComment')
call CheckGroup(7, 'd12', 'iclNumber')
call CheckGroup(7, 'hF', 'iclNumber')
call CheckGroup(7, '<R>', 'iclConstant')
call CheckGroup(8, '$W', 'iclNumber')
call CheckGroup(8, 'b1', 'iclNumber')
call CheckGroup(8, 'Next', 'iclTypeName')

" Decimal words inside a label can also occur as separate callback arguments.
call setline(1, ["ReadCallBack M p 'hA5 123 8'hFF <D>;",
      \ "WriteCallBack M p 'd1 0 1_2 3;", "Attribute tag = 'b01 123';",
      \ "Attribute a = 'hA5 123 status // Module'; Module Source {}",
      \ "Attribute b = 'D12 0 1_2", "  status /* Port'; DataInPort Module;",
      \ 'Module Visible {}'])
call CheckGroup(1, 'hA5', 'iclNumber')
call CheckGroup(1, '123', 'iclNumber')
call CheckGroup(1, 'hFF', 'iclNumber')
call CheckGroup(2, 'd1', 'iclNumber')
call CheckGroup(2, '1_2', 'iclNumber')
call CheckGroup(3, '123', 'iclString')
call CheckGroup(4, '//', 'iclString')
call CheckGroup(4, 'Source', 'iclTypeName')
call CheckGroup(5, '1_2', 'iclString')
call CheckGroup(6, '/*', 'iclString')
call CheckGroup(6, 'Module', 'iclName')
call CheckGroup(7, 'Visible', 'iclTypeName')

" Punctuation in a closed Origen label can look like a mux or concatenation.
call setline(1, ["Attribute a = 'hA5: state // Module'; Module Source {}",
      \ "Parameter b = 'd12 (test) // Enum'; DataOutPort Port;",
      \ "LocalParameter c = 'B01, mode /* ScanMux'; DataInPort Enum;",
      \ "Attribute d = 'hF:", "  it\\'s ready // Source'; Module Visible {}",
      \ "ScanMux m SelectedBy s { 'hA: Source; 'hB: Port; }",
      \ "Parameter p = 'b1, 8'hFF; Attribute s = 'next';",
      \ "Attribute a = 'hF /* actual 'comment' */; Module Next {}"])
call CheckGroup(1, 'hA5', 'iclString')
call CheckGroup(1, '//', 'iclString')
call CheckGroup(1, 'Source', 'iclTypeName')
call CheckGroup(2, 'test', 'iclString')
call CheckGroup(2, 'Port;', 'iclName')
call CheckGroup(3, '/*', 'iclString')
call CheckGroup(3, 'Enum', 'iclName')
call CheckGroup(4, 'hF', 'iclString')
call CheckGroup(5, 'Source', 'iclString')
call CheckGroup(5, 'Visible', 'iclTypeName')
call CheckGroup(6, 'hA', 'iclNumber')
call CheckGroup(6, 'Source', 'iclName')
call CheckGroup(6, 'hB', 'iclNumber')
call CheckGroup(7, 'b1', 'iclNumber')
call CheckGroup(7, 'hFF', 'iclNumber')
call CheckGroup(7, 'next', 'iclString')
call CheckGroup(8, 'hF', 'iclNumber')
call CheckGroup(8, 'actual', 'iclBlockComment')
call CheckGroup(8, 'Next', 'iclTypeName')
call setline(9, ["Attribute name = /* label */ 'hA[0] // text'; Module After {}",
      \ "Attribute tag = 'one', 'b1+status // text'; DataInPort Source;",
      \ "Parameter num = 'd1, /* quote '; */ 4'b0101;",
      \ "ScanMux mux SelectedBy s { 'hF: Port // devices';", '  ; }'])
call CheckGroup(9, 'label', 'iclBlockComment')
call CheckGroup(9, '[0]', 'iclString')
call CheckGroup(9, 'After', 'iclTypeName')
call CheckGroup(10, '+', 'iclString')
call CheckGroup(10, 'Source', 'iclName')
call CheckGroup(11, 'd1', 'iclNumber')
call CheckGroup(11, 'quote', 'iclBlockComment')
call CheckGroup(12, 'hF', 'iclNumber')
call CheckGroup(12, 'devices', 'iclLineComment')
call setline(1, ["ScanMux mux SelectedBy s { 1'b0, 'hF: Port // devices';",
      \ '  ; }', "Attribute a = 'hF/2 // text'; Module Visible {}",
      \ "Attribute e = 'hF, 2nd /* text'; Module After {}",
      \ "Parameter N = 'd1, 2 /* quote '; */; Module Next {}",
      \ "LocalParameter /* name */ Module /* value */ = $tag,",
      \ "  'hF, 2nd /* text', 'b1/2 // more'; Module Last {}"])
call CheckGroup(1, 'hF', 'iclNumber')
call CheckGroup(1, 'Port', 'iclName')
call CheckGroup(1, 'devices', 'iclLineComment')
call CheckGroup(3, '//', 'iclString')
call CheckGroup(3, 'Visible', 'iclTypeName')
call CheckGroup(4, '/*', 'iclString')
call CheckGroup(4, 'After', 'iclTypeName')
call CheckGroup(5, 'd1', 'iclNumber')
call CheckGroup(5, 'quote', 'iclBlockComment')
call CheckGroup(5, 'Next', 'iclTypeName')
call CheckGroup(6, 'Module', 'iclName')
call CheckGroup(6, '$tag', 'iclParameter')
call CheckGroup(7, '/*', 'iclString')
call CheckGroup(7, '//', 'iclString')
call CheckGroup(7, 'Last', 'iclTypeName')

" Punctuation that distinguishes a label can precede braces and semicolons.
call setline(1, ["Attribute label = 'hF[2] { // text }'; Module First {}",
      \ "LocalParameter Source = 'hA5: state; // Module'; DataInPort Enum;",
      \ "Parameter p = $prefix, 'b0,@address // label'; Module Second {}",
      \ "Attribute path = 'hA, /data // label'; Module Third {}",
      \ "Attribute rev = 'd1, 2.3 /* label'; Module Fourth {}",
      \ "Parameter mask = 'd1, 8'hFF /* quote '; */; Module Last {}",
      \ "Parameter n = 'hA; // actual comment ';",
      \ "Parameter k = 'b0, $width /* quote '; */; Module Next {}"])
call CheckGroup(1, '//', 'iclString')
call CheckGroup(1, 'First', 'iclTypeName')
call CheckGroup(2, 'state', 'iclString')
call CheckGroup(2, 'Enum', 'iclName')
call CheckGroup(3, '@address', 'iclString')
call CheckGroup(3, 'Second', 'iclTypeName')
call CheckGroup(4, '/data', 'iclString')
call CheckGroup(4, 'Third', 'iclTypeName')
call CheckGroup(5, '/*', 'iclString')
call CheckGroup(5, 'Fourth', 'iclTypeName')
call CheckGroup(6, 'd1', 'iclNumber')
call CheckGroup(6, 'quote', 'iclBlockComment')
call CheckGroup(6, 'Last', 'iclTypeName')
call CheckGroup(7, 'hA', 'iclNumber')
call CheckGroup(7, 'actual', 'iclLineComment')
call CheckGroup(8, 'b0', 'iclNumber')
call CheckGroup(8, '$width', 'iclParameter')
call CheckGroup(8, 'quote', 'iclBlockComment')
call CheckGroup(8, 'Next', 'iclTypeName')
call setline(1, ['Parameter W = 8;',
      \ "Parameter P = $W'hAB, 8'hF, (2) /* quote '; */; Module Next {}",
      \ "Parameter Q = $W'hAB, 8 'hF, 2+3 /* quote '; */; Module Next {}"])
for row in [2, 3]
  call CheckGroup(row, 'hF', 'iclNumber')
  call CheckGroup(row, '2', 'iclNumber')
  call CheckGroup(row, 'quote', 'iclBlockComment')
  call CheckGroup(row, 'Next', 'iclTypeName')
endfor
for op in ['+', '-', '*', '/', '%']
  call setline(1, "Attribute a = $W'hAB, 8 'hF, 12" . op . "3 // quote ';")
  call CheckGroup(1, 'hF', 'iclNumber')
  call CheckGroup(1, '12', 'iclNumber')
  call CheckGroup(1, 'quote', 'iclLineComment')
endfor

" Origen quoted lists can have the same prefix as an IEEE concatenation.
call setline(1, ["Attribute tag = 'hF, 2'; Module After {}",
      \ "Parameter p = 'B1, 3, 4' /* end */, 'next';",
      \ "LocalParameter q = $prefix, 'd12, (4 +",
      \ "  $count) / 2'; DataInPort Source;",
      \ "Attribute tag = 'hA, 2 \\'units\\''; Module Visible {}",
      \ "Parameter n = 'hF, 8'b0101, $W'hFF;",
      \ "Attribute n = 'hF, 2 / 1 /* real '; */; Module Last {}",
      \ "Parameter n = 'hF, 2 // quote ',", '  ; Module Next {}'])
call CheckGroup(1, 'hF', 'iclString')
call CheckGroup(1, '2', 'iclString')
call CheckGroup(1, 'After', 'iclTypeName')
call CheckGroup(2, '4', 'iclString')
call CheckGroup(2, 'end', 'iclBlockComment')
call CheckGroup(2, 'next', 'iclString')
call CheckGroup(3, '$prefix', 'iclParameter')
call CheckGroup(3, 'd12', 'iclString')
call CheckGroup(4, '$count', 'iclString')
call CheckGroup(4, 'Source', 'iclName')
call CheckGroup(5, 'units', 'iclString')
call CheckGroup(5, 'Visible', 'iclTypeName')
call CheckGroup(6, 'hF', 'iclNumber')
call CheckGroup(6, 'b0101', 'iclNumber')
call CheckGroup(6, '$W', 'iclNumber')
call CheckGroup(7, 'hF', 'iclNumber')
call CheckGroup(7, '/', 'iclOperator')
call CheckGroup(7, 'real', 'iclBlockComment')
call CheckGroup(7, 'Last', 'iclTypeName')
call CheckGroup(8, 'hF', 'iclNumber')
call CheckGroup(8, 'quote', 'iclLineComment')
call CheckGroup(9, 'Next', 'iclTypeName')

" Text after decimal fields can disambiguate a quoted Origen list.
call setline(1, ["Attribute label = 'hA, 2 days // text'; Module First {}",
      \ "LocalParameter p = 'b1, 2, 3, mode /* text'; Module Second {}",
      \ "Parameter p = $prefix, 'D12, 4 / 2,",
      \ "  5 cycles; it\\'s ready // text' /* end */; Module Third {}",
      \ "Parameter n = 'hF, $count /* literal '; */; Module Fourth {}",
      \ "Attribute n = 'd1, 1 / 2 // actual ',", '  ; Module Fifth {}',
      \ "Parameter p = 'hA, 4'b0010 /* quote '; */; Module Sixth {}"])
call CheckGroup(1, 'hA', 'iclString')
call CheckGroup(1, '//', 'iclString')
call CheckGroup(1, 'First', 'iclTypeName')
call CheckGroup(2, 'mode', 'iclString')
call CheckGroup(2, '/*', 'iclString')
call CheckGroup(2, 'Second', 'iclTypeName')
call CheckGroup(3, '$prefix', 'iclParameter')
call CheckGroup(3, 'D12', 'iclString')
call CheckGroup(4, 'ready', 'iclString')
call CheckGroup(4, 'end', 'iclBlockComment')
call CheckGroup(4, 'Third', 'iclTypeName')
call CheckGroup(5, 'hF', 'iclNumber')
call CheckGroup(5, '$count', 'iclParameter')
call CheckGroup(5, 'literal', 'iclBlockComment')
call CheckGroup(5, 'Fourth', 'iclTypeName')
call CheckGroup(6, 'd1', 'iclNumber')
call CheckGroup(6, 'actual', 'iclLineComment')
call CheckGroup(7, 'Fifth', 'iclTypeName')
call CheckGroup(8, 'hA', 'iclNumber')
call CheckGroup(8, 'b0010', 'iclNumber')
call CheckGroup(8, 'quote', 'iclBlockComment')
call CheckGroup(8, 'Sixth', 'iclTypeName')

" A path or escape can introduce text after later list fields.
for [description, ending] in [[', /data', ''], [" \\'days\\'", ''],
      \ [", \\\\share", ''], [" \\'hF", "\\'"]]
  for marker in ['//', '/*']
    call setline(1, ["Attribute a = 'hA, 2" . description . ' ' . marker
          \ . ' text' . ending . "'; Module Tail {}", 'Module Following {}'])
    syntax sync fromstart
    call CheckGroup(1, 'hA', 'iclString')
    call CheckGroup(1, marker, 'iclString')
    call CheckGroup(1, 'Tail', 'iclTypeName')
    call CheckGroup(2, 'Following', 'iclTypeName')
  endfor
endfor

" Assignment boundaries can occur inside a comment within a based number.
call setline(1, ["Parameter n = 'h /* } ; */ AB, 4'b1010; Module First {}",
      \ "Attribute a = $W /* { */ 'h // ;", '  FE; Module Second {}',
      \ "Parameter p = \"before ; }\", 'b1, 2'; Module Third {}",
      \ "Attribute q = 'one; {', 'hF, 4'; Module Fourth {}",
      \ "Parameter V = /**/$Width'hA5;",
      \ "Attribute a = /* gap */ 'hA, 2'; Module Fifth {}"])
call CheckGroup(1, '}', 'iclBlockComment')
call CheckGroup(1, 'AB', 'iclNumber')
call CheckGroup(1, 'First', 'iclTypeName')
call CheckGroup(2, '$W', 'iclNumber')
call CheckGroup(2, '//', 'iclLineComment')
call CheckGroup(3, 'FE', 'iclNumber')
call CheckGroup(3, 'Second', 'iclTypeName')
call CheckGroup(4, 'b1', 'iclString')
call CheckGroup(4, 'Third', 'iclTypeName')
call CheckGroup(5, 'hF', 'iclString')
call CheckGroup(5, 'Fourth', 'iclTypeName')
call CheckGroup(6, '$Width', 'iclNumber')
call CheckGroup(7, 'hA', 'iclString')
call CheckGroup(7, 'Fifth', 'iclTypeName')
" Many operators before the first comment used to trigger repeated scans.
let saved_col = &l:synmaxcol
setlocal synmaxcol=0
call setline(1, ["Parameter p = $width + " . repeat('12+', 2400) . "3 // quote ';",
      \ '  ; Module After {}'])
syntax sync fromstart
call CheckGroup(1, '3 //', 'iclNumber')
call CheckGroup(1, 'quote', 'iclLineComment')
call CheckGroup(2, 'After', 'iclTypeName')
let &l:synmaxcol = saved_col
" Preserve identifier colors while editing bare operands and invalid names.
call setline(1, ['DataOutPort out { Source a + b; }', 'DataInPort F-G[2];',
      \ 'Parameter n = $width + 123 - Module;', 'Attribute d = (a + Source);'])
call CheckGroup(1, 'b;', 'iclName')
call CheckGroup(2, 'G[', 'iclName')
call CheckGroup(3, 'Module', 'iclName')
call CheckGroup(4, 'Source', 'iclName')

call setline(1, ['Instance x Of :: /* pause */ Module;',
      \ 'Instance y Of ns /* note */ :: Source;'])
call CheckGroup(1, 'pause', 'iclBlockComment')
call CheckGroup(1, 'Module', 'iclTypeName')
call CheckGroup(2, 'ns /*', 'iclTypeName')
call CheckGroup(2, 'note', 'iclBlockComment')
call CheckGroup(2, 'Source', 'iclTypeName')

" Numbers may span lexer NUMGAP whitespace/comments, which retain their groups.
call setline(1, ["Module M { Parameter P = 'h", 'A5;',
      \ "Parameter Q = 'h /* comment */ A5;",
      \ "Parameter R = $WIDTH /* width */ 'B // digits", '10_x;',
      \ "Parameter S = 8", "/* width */ 'D /* digits", '*/ 12_3;',
      \ "Parameter T = 'H /* stars **/ FF; Parameter after = 1;",
      \ 'ToClockPort c { Period 10ns; }',
      \ 'Attribute text = "8''h /* text */ A5 10ns";',
      \ "Parameter bad = 'h;", 'A5; Parameter following = 2;',
      \ "Parameter bad = 'b /* no digits */ ;", 'FACE;',
      \ "Parameter bad = 'h /* closed */ ; /* separate */ FACE;",
      \ 'Module Next {}', '}'])
call CheckGroup(1, "'h", 'iclNumber')
call CheckGroup(2, 'A5', 'iclNumber')
call CheckGroup(3, "'h", 'iclNumber')
call CheckGroup(3, 'comment', 'iclBlockComment')
call CheckGroup(3, 'A5', 'iclNumber')
call CheckGroup(4, '$WIDTH', 'iclNumber')
call CheckGroup(4, 'width', 'iclBlockComment')
call CheckGroup(4, "'B", 'iclNumber')
call CheckGroup(4, 'digits', 'iclLineComment')
call CheckGroup(5, '10_x', 'iclNumber')
call CheckGroup(6, '8', 'iclNumber')
call CheckGroup(7, 'width', 'iclBlockComment')
call CheckGroup(7, "'D", 'iclNumber')
call CheckGroup(7, 'digits', 'iclBlockComment')
call CheckGroup(8, '*/', 'iclBlockComment')
call CheckGroup(8, '12_3', 'iclNumber')
call CheckGroup(9, 'stars', 'iclBlockComment')
call CheckGroup(9, 'FF', 'iclNumber')
call CheckGroup(9, 'after', 'iclName')
call CheckGroup(10, '10ns', 'iclNumber')
call CheckGroup(10, 'ns', 'iclNumber')
call CheckGroup(11, 'A5', 'iclString')
call CheckGroup(11, '10ns', 'iclString')
call CheckGroup(13, 'A5', '')
call CheckGroup(13, 'following', 'iclName')
call CheckGroup(14, 'no digits', 'iclBlockComment')
call CheckGroup(15, 'FACE', '')
call CheckGroup(16, 'FACE', '')
call CheckGroup(17, 'Module', 'iclTypeKeyword')
for unit in ['as', 'fs', 'ps', 'ns', 'us', 'ms', 's']
  call setline(19, 'ToClockPort c { Period 1_000' . unit . '; }')
  call CheckGroup(19, '1_000' . unit, 'iclNumber')
  call CheckGroup(19, unit . ';', 'iclNumber')
endfor
call setline(19, ["Parameter P = 'h /* stars ***", '*/ A5;'])
call CheckGroup(19, "'h", 'iclNumber')
call CheckGroup(19, 'stars', 'iclBlockComment')
call CheckGroup(20, 'A5', 'iclNumber')
call setline(19, ['Parameter bad = 10nseconds;',
      \ "Parameter bad = 'h /* unterminated", 'A5;'])
call CheckGroup(19, '10nseconds', '')
call CheckGroup(21, 'A5', 'iclBlockComment')

" IEEE 6.3.3(b). Check each occurrence, including references after declarations.
let cases = expand('<sfile>:p:h') . '/../../cases/'
let contexts = cases . 'ours/keyword_contexts/'
let names = split(join(readfile(contexts . 'names.txt')))
      \ + ['DataInOutPort', 'IRSelectPort']
let templates = glob(contexts . '*.icl', 0, 1)
call assert_true(len(names) >= 94 && len(templates) >= 58)
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/names.icl')
for template in templates
  let parts = split(readfile(template)[0], 'ProbeName', 1)
  call assert_true(len(parts) > 1, template)
  call setline(1, map(copy(names), 'join(parts, v:val)'))
  for i in range(len(names))
    let column = 1
    for part in parts[:-2]
      let column += strlen(part)
      let group = synIDattr(synID(i + 1, column, 1), 'name')
      call assert_match('^icl\%(Name\|TypeName\|Parameter\)$', group,
            \ fnamemodify(template, ':t') . ' ' . names[i] . ' column ' . column)
      let column += strlen(names[i])
    endfor
  endfor
endfor

call setline(1, ['Source ~ /* inverted */ Module;',
      \ 'Port Instance; Chain AccessLink { Port Module; }',
      \ 'BSDLEntity ScanMux; AllowBroadcastOnScanInterface Port;',
      \ 'InputPort Enum = child /* path */ . Source;',
      \ 'WriteCallBack ::Module::Enum /* procedure */ Source <D>;',
      \ 'ReadCallBack $ns Module <R>;',
      \ "Enum /* a */ Mode { Source = 1'b0; /* b */ Module = 1'b1; }",
      \ "LogicSignal gate { (Module == 1'b1) ? Source[2:0] : ~Port; }",
      \ 'ResetValue Enum; DefaultLoadValue Module; Enable Source;',
      \ 'DifferentialInvOf ClockPort; DataInPort after;'])
call CheckGroup(1, 'Module;', 'iclName')
call CheckGroup(1, 'inverted', 'iclBlockComment')
call CheckGroup(2, 'Instance', 'iclName')
call CheckGroup(2, 'AccessLink', 'iclName')
call CheckGroup(3, 'ScanMux', 'iclName')
call CheckGroup(3, 'Port;', 'iclName')
call CheckGroup(4, 'child', 'iclName')
call CheckGroup(4, 'Source', 'iclName')
call CheckGroup(5, 'Module', 'iclTypeName')
call CheckGroup(5, 'Enum', 'iclTypeName')
call CheckGroup(5, 'Source', 'iclName')
call CheckGroup(5, '<D>', 'iclConstant')
call CheckGroup(6, '$ns', 'iclParameter')
call CheckGroup(6, 'Module', 'iclName')
call CheckGroup(7, 'Source', 'iclName')
call CheckGroup(7, 'Module', 'iclName')
call CheckGroup(7, "1'b1", 'iclNumber')
call CheckGroup(8, 'Module', 'iclName')
call CheckGroup(8, 'Source', 'iclName')
call CheckGroup(8, ':0', '')
call CheckGroup(8, ': ~', 'iclOperator')
call CheckGroup(8, 'Port', 'iclName')
call CheckGroup(9, 'Enum', 'iclName')
call CheckGroup(9, 'Module', 'iclName')
call CheckGroup(9, 'Source', 'iclName')
call CheckGroup(10, 'ClockPort', 'iclName')
call CheckGroup(10, 'after', 'iclName')
call setline(1, ["DataMux mux SelectedBy s { 1'b0 : /* value */ Source; 1'b1:Module; }",
      \ 'Instance u Of ns::Enum; Alias result = u.Port[7:0];'])
call CheckGroup(1, 'Source', 'iclName')
call CheckGroup(1, 'Module', 'iclName')
call CheckGroup(2, 'Enum', 'iclTypeName')
call CheckGroup(2, 'Port', 'iclName')
call CheckGroup(2, ':0', '')
call setline(1, ['LogicSignal flag /* index */ [$WIDTH-1:0] { Source && Port; }',
      \ 'LogicSignal bit[0] { Module; } DataInPort after;'])
call CheckGroup(1, 'index', 'iclBlockComment')
call CheckGroup(1, '$WIDTH', 'iclParameter')
call CheckGroup(1, 'Source', 'iclName')
call CheckGroup(2, 'Module', 'iclName')
call CheckGroup(2, 'DataInPort', 'iclPort')

" IEEE 6.4.17 uses anonymous lists where 6.4.16 declares an interface.
call setline(1, ['AccessLink tap Of STD_1149_1_2013 { BSDLEntity chip; R {',
      \ '  ScanInterface /* list */ { Module.Source; ScanMux; }',
      \ '  ActiveSignals { Port[2]; Enum; }', '} }',
      \ 'ScanInterface /* name */ Module { Port Instance; }'])
call CheckGroup(2, 'list', 'iclBlockComment')
call CheckGroup(2, 'Module', 'iclName')
call CheckGroup(2, 'Source', 'iclName')
call CheckGroup(2, 'ScanMux', 'iclName')
call CheckGroup(3, 'Port', 'iclName')
call CheckGroup(3, '2', 'iclNumber')
call CheckGroup(3, 'Enum', 'iclName')
call CheckGroup(5, 'Module', 'iclName')
call CheckGroup(5, 'Port', 'iclProperty')
call CheckGroup(5, 'Instance', 'iclName')
call setline(1, ['AccessLink tap Of STD_1149_1_2001 {',
      \ '  BSDLEntity /* id */ Enum; // instructions',
      \ '  Module /* first */ { ScanInterface { child.Port; } }',
      \ '  /* next */ BSDLEntity { ActiveSignals { Module; } }',
      \ '  read_id { ScanInterface { Mode; } ActiveSignals { Source; } }',
      \ '} Module next {}'])
call CheckGroup(2, 'Enum', 'iclName')
call CheckGroup(2, 'instructions', 'iclLineComment')
call CheckGroup(3, 'Module', 'iclName')
call CheckGroup(3, 'first', 'iclBlockComment')
call CheckGroup(3, 'ScanInterface', 'iclDeclaration')
call CheckGroup(3, 'Port', 'iclName')
call CheckGroup(4, 'next', 'iclBlockComment')
call CheckGroup(4, 'BSDLEntity', 'iclName')
call CheckGroup(4, 'ActiveSignals', 'iclProperty')
call CheckGroup(5, 'read_id', 'iclName')
call CheckGroup(5, 'Source', 'iclName')
call CheckGroup(6, 'Module', 'iclTypeKeyword')
call setline(1, ['AccessLink custom Of High /* custom protocol */ {',
      \ '  Module { "}" /* } */ Source; } // {', '}',
      \ 'AccessLink other Of Generic { { ScanInPort; } } Module next {}'])
call CheckGroup(1, 'High', 'iclTypeName')
call CheckGroup(1, 'custom protocol', 'iclBlockComment')
call CheckGroup(2, 'Module', '')
call CheckGroup(2, '"}"', 'iclString')
call CheckGroup(2, '/*', 'iclBlockComment')
call CheckGroup(2, 'Source', '')
call CheckGroup(2, '//', 'iclLineComment')
call CheckGroup(4, 'Generic', 'iclConstant')
call CheckGroup(4, 'ScanInPort', '')
call CheckGroup(4, 'Module', 'iclTypeKeyword')
" IEEE 6.4.17. An apostrophe in generic text cannot hide the closing brace.
call setline(5, ["AccessLink tap Of Custom { ' }", 'Attribute title = "Users'' names";',
      \ 'Module Done {}'])
call CheckGroup(5, "'", '')
call CheckGroup(6, 'Attribute', 'iclDeclaration')
call CheckGroup(6, 'names', 'iclString')
call CheckGroup(7, 'Done', 'iclTypeName')
call setline(1, readfile(cases . 'ours/module/portgroup_keyword.icl'))
call CheckGroup(1, 'Module[', 'iclName')
call CheckGroup(1, 'Instance', 'iclName')
call CheckGroup(1, 'AccessLink', 'iclName')
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/include.icl')
call setline(1, ["#include 'b01.icl'", "#include 'hA5/path.icl'", "Parameter P = 'b01;",
      \ '#include /* path */', '', "  'hA5/file.icl';", '#include // path',
      \ "  'b01.icl'", "Parameter P = 'hA5;",
      \ "Attribute label = 'first \\'quoted\\'", "  // Module'; Parameter next = 8'hAB;"])
call CheckGroup(1, 'b01', 'iclString')
call CheckGroup(1, '.icl', 'iclString')
call CheckGroup(2, 'hA5', 'iclString')
call CheckGroup(3, 'b01', 'iclNumber')
call CheckGroup(4, 'path', 'iclBlockComment')
call CheckGroup(6, 'hA5', 'iclString')
call CheckGroup(6, '.icl', 'iclString')
call CheckGroup(7, 'path', 'iclLineComment')
call CheckGroup(8, 'b01', 'iclString')
call CheckGroup(9, 'hA5', 'iclNumber')
call CheckGroup(10, 'first', 'iclString')
call CheckGroup(11, 'Module', 'iclString')
call CheckGroup(11, 'next', 'iclName')
call CheckGroup(11, 'AB', 'iclNumber')

" Published ScanMux shorthand and the older structured AccessLink spelling.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/legacy.icl')
call setline(1, ['ScanMux Module /* mux */ sr { 0 : Port; }',
      \ 'ScanMux bus[3:0] // selector',
      \ '  select_bit /* branches */ { 0 : other; }',
      \ 'ScanMux Source SelectedBy Module { 0 : Port; }',
      \ 'AccessLink tap Of STD_1149_1 /* protocol */ { // entity',
      \ '  BSDL_Entity /* name */ Port; Module { ScanPath { Enum; } }',
      \ '  Source { ScanInterface { u.Module; } ActiveSignals { Port; } }',
      \ '} Module after {}',
      \ 'AccessLink a Of STD_1149_1 { BSDL_Entity }',
      \ 'AccessLink b Of Custom { BSDL_Entity chip; Module { ScanPath {} } }',
      \ 'Instance u Of STD_1149_1; Module ScanPath {}'])
call CheckGroup(1, 'Module', 'iclName')
call CheckGroup(1, 'sr', 'iclName')
call CheckGroup(2, 'selector', 'iclLineComment')
call CheckGroup(3, 'select_bit', 'iclName')
call CheckGroup(4, 'Source', 'iclName')
call CheckGroup(4, 'SelectedBy', 'iclProperty')
call CheckGroup(4, 'Module', 'iclName')
call CheckGroup(5, 'STD_1149_1', 'iclConstant')
call CheckGroup(5, 'protocol', 'iclBlockComment')
call CheckGroup(5, 'entity', 'iclLineComment')
call CheckGroup(6, 'BSDL_Entity', 'iclProperty')
call CheckGroup(6, 'Port', 'iclName')
call CheckGroup(6, 'Module', 'iclName')
call CheckGroup(6, 'ScanPath', 'iclDeclaration')
call CheckGroup(6, 'Enum', 'iclName')
call CheckGroup(7, 'Source', 'iclName')
call CheckGroup(7, 'Module', 'iclName')
call CheckGroup(7, 'ActiveSignals', 'iclProperty')
call CheckGroup(7, 'Port', 'iclName')
call CheckGroup(8, 'Module', 'iclTypeKeyword')
call CheckGroup(9, 'STD_1149_1', 'iclTypeName')
call CheckGroup(9, 'BSDL_Entity', '')
call CheckGroup(10, 'Module', '')
call CheckGroup(10, 'ScanPath', '')
call CheckGroup(11, 'STD_1149_1', 'iclTypeName')
call CheckGroup(11, 'ScanPath', 'iclTypeName')

" Generic text can share the old header. Quoted braces must stay local.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/legacy_text.icl')
call setline(1, ['AccessLink b Of STD_1149_1 { BSDL_Entity chip; "}" }',
      \ 'Module after {}',
      \ 'AccessLink c Of STD_1149_1 { BSDL_Entity chip; read {',
      \ '  ScanPath { x; } "}" { nested { text } Module }',
      \ '} write { ScanPath { y; } } } Module next {}'])
call CheckGroup(1, '"}"', 'iclString')
call CheckGroup(2, 'Module', 'iclTypeKeyword')
call CheckGroup(4, '"}"', 'iclString')
call CheckGroup(4, 'Module', '')
call CheckGroup(5, 'write', 'iclName')
call CheckGroup(5, 'y;', 'iclName')
call CheckGroup(5, 'Module', 'iclTypeKeyword')
call setline(6, ['AccessLink a Of STD_1149_1 { BSDL_Entity chip; read {',
      \ '  ScanPath { "}" } ScanInterface { { u.v; } "}" } ActiveSignals { "}" }',
      \ '} } Module tail {}'])
call CheckGroup(7, '"}"', 'iclString')
call CheckGroup(7, 'ScanInterface', 'iclDeclaration')
call CheckGroup(7, 'ActiveSignals', 'iclProperty')
call CheckGroup(8, 'Module', 'iclTypeKeyword')

" IEEE 6.3.6. Mixed line endings leave CR bytes in a Unix buffer.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/mixed.icl')
call setline(1, ["Module\r", "M\t{\r", "DataInPort\r", '  Module;',
      \ "LogicSignal\r", "Source[1:0]\r", '{Module | Port;}',
      \ "Parameter X = 8'h\r", ' AF;', "Period 10\r", 'ns;',
      \ "ReadCallBack ::\r", "Module\r", ' Source <R>;',
      \ "Instance\rnode Of n::\r/* type */ Port;", '}'])
call CheckGroup(2, 'M', 'iclTypeName')
call CheckGroup(4, 'Module', 'iclName')
call CheckGroup(6, 'Source', 'iclName')
call CheckGroup(7, 'Module', 'iclName')
call CheckGroup(8, "'h", 'iclNumber')
call CheckGroup(9, 'AF', 'iclNumber')
call CheckGroup(11, 'ns', 'iclNumber')
call CheckGroup(13, 'Module', 'iclTypeName')
call CheckGroup(14, 'Source', 'iclName')
call CheckGroup(15, 'node', 'iclName')
call CheckGroup(15, 'Port', 'iclTypeName')

" First query near the end of a 16-state enum, before scanning its header.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/states.icl')
call setline(1, ['Enum states {'] + map(range(15), '"  state" . v:val . " = " . v:val . ";"')
      \ + ['  Module = 15;', '}', 'Module next {}'])
call CheckGroup(17, 'Module', 'iclName')
call CheckGroup(19, 'Module', 'iclTypeKeyword')
" Query the tail first in fresh buffers, past the old synchronization window.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/long.icl')
call setline(1, ['Enum modes {'] + map(range(256), '"  mode" . v:val . " = " . v:val . ";"')
      \ + ['  Module = 256;', '}', 'Module next {}'])
call CheckGroup(258, 'Module', 'iclName')
call CheckGroup(260, 'Module', 'iclTypeKeyword')
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/long-comment.icl')
call setline(1, ['/*'] + repeat(['  data'], 256) + ['Module */', 'Module next {}'])
call CheckGroup(258, 'Module', 'iclBlockComment')
call CheckGroup(259, 'Module', 'iclTypeKeyword')

execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/example.pdl')
call assert_equal('pdl', &filetype)
call assert_equal('pdl', get(b:, 'current_syntax', ''))
call setline(1, ['iPDLLevel 1 -version STD_1687_2014',
      \ 'iProcsForModule Demo',
      \ 'iProc run {value} {',
      \ '  iWrite reg[7:0] 0xAX',
      \ '  iRead reg 0b1x',
      \ '  if {$value} { iCall child.ns::helper }',
      \ '  set status "value=[iGetStatus]"',
      \ '  iNote "iWrite Module 0xAA"',
      \ '  # iWrite Module TODO',
      \ '  set text value#not_comment',
      \ '  Module Foo',
      \ '}'])
call CheckGroup(1, 'iPDLLevel', 'pdlCommand')
call CheckGroup(1, '-version', 'pdlOption')
call CheckGroup(1, 'STD_1687_2014', 'pdlConstant')
call CheckGroup(3, 'run', 'pdlProcedure')
call CheckGroup(4, 'iWrite', 'pdlCommand')
call CheckGroup(4, '0xAX', 'pdlNumber')
call CheckGroup(5, '0b1x', 'pdlNumber')
call CheckGroup(6, 'if', 'tclConditional')
call CheckGroup(6, '$value', 'tclVarRef')
call CheckGroup(6, 'child.ns::helper', 'pdlProcedure')
call CheckGroup(7, 'iGetStatus', 'pdlCommand')
call CheckGroup(8, 'iWrite', 'tclString')
call CheckGroup(9, 'iWrite', 'tclComment')
call assert_notequal('tclComment', synIDattr(synID(10, stridx(getline(10), '#') + 1, 1), 'name'))
call CheckGroup(11, 'Module', '')
call setline(13, 'iState reg 0xAA -LastReadValue; iSetFail "bad" -quit')
call CheckGroup(13, '-LastReadValue', 'pdlOption')
call CheckGroup(13, '-quit', 'pdlOption')
call setline(14, ['iGetReadData reg -hex',
      \ 'set data "[iGetReadData reg -hex]"',
      \ 'iNote "iGetReadData reg -hex"'])
call CheckGroup(14, '-hex', 'pdlOption')
call CheckGroup(15, '-hex', 'pdlOption')
call CheckGroup(16, '-hex', 'tclString')
" IEEE 1687-2014 7.9.21: tags are options, but quoted note text is data.
call setline(17, ['iNote -comment "test conditions should be stable now"',
      \ 'iNote -status "INFO: PLLs started"',
      \ 'set note "[iNote -status "ready"]"',
      \ 'iNote -comment "-status is literal text"'])
call CheckGroup(17, '-comment', 'pdlOption')
call CheckGroup(18, '-status', 'pdlOption')
call CheckGroup(19, '-status', 'pdlOption')
call CheckGroup(20, '-status', 'tclString')
" Braced Tcl messages suppress substitutions, including nested braces.
call setline(1, ['iNote -status {iApply {iRead} $arg [iCall test] -hex}; iReset',
      \ 'iNote {escaped \} brace \{ iScan}', 'iSetFail {iWrite',
      \ '  # iMerge 0xA} -quit', 'iNote -comment \', '  {iProc}',
      \ 'iNote -comment "value $arg [iGetStatus]"', 'iApply'])
for word in ['iApply', 'iRead', '$arg', 'iCall', '-hex']
  call CheckGroup(1, word, 'pdlMessage')
endfor
call CheckGroup(1, 'iReset', 'pdlCommand')
call CheckGroup(2, 'iScan', 'pdlMessage')
call CheckGroup(3, 'iWrite', 'pdlMessage')
call CheckGroup(4, '0xA', 'pdlMessage')
call CheckGroup(4, '-quit', 'pdlOption')
call CheckGroup(5, '\', 'tclLineContinue')
call CheckGroup(6, 'iProc', 'pdlMessage')
call CheckGroup(7, '$arg', 'tclVarRef')
call CheckGroup(7, 'iGetStatus', 'pdlCommand')
call CheckGroup(8, 'iApply', 'pdlCommand')
call setline(21, ['iScan tap 8 -skip_model_state_simulation',
      \ 'iNote "-skip_model_state_simulation"',
      \ '# -skip_model_state_simulation'])
call CheckGroup(21, '-skip_model_state_simulation', 'pdlOption')
call CheckGroup(22, '-skip_model_state_simulation', 'tclString')
call CheckGroup(23, '-skip_model_state_simulation', 'tclComment')
call assert_equal('# %s', &commentstring)
call assert_equal([3, 6, 0], [&shiftwidth, &tabstop, &expandtab])

" IEEE 7.6(k) and 7.9.5. The opening body brace starts a new command.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/body-comments.pdl')
call setline(1, ['iProc run {} { # iWrite r 0xA -hex', '  iApply', '}',
      \ 'iProc read {{iReset 0}} {# iRead r \', '  iReset', '  iWrite r 1', '}',
      \ 'iTopProc top {} \', '  { # iApply', '  iReset', '}',
      \ 'iProc original { # iWrite', '  iRead r', '}',
      \ 'iProc normal {} { iRead r; # iWrite', '  iApply', '}'])
call CheckGroup(1, '#', 'tclComment')
call CheckGroup(1, 'iWrite', 'tclComment')
call CheckGroup(1, '0xA', 'tclComment')
call CheckGroup(2, 'iApply', 'pdlCommand')
call CheckGroup(4, 'iReset', 'pdlName')
call CheckGroup(4, 'iRead', 'tclComment')
call CheckGroup(5, 'iReset', 'tclComment')
call CheckGroup(6, 'iWrite', 'pdlCommand')
call CheckGroup(8, '\', 'tclLineContinue')
call CheckGroup(9, 'iApply', 'tclComment')
call CheckGroup(10, 'iReset', 'pdlCommand')
call CheckGroup(12, 'iWrite', 'tclComment')
call CheckGroup(13, 'iRead', 'pdlCommand')
call CheckGroup(15, 'iRead', 'pdlCommand')
call CheckGroup(15, 'iWrite', 'tclComment')
call CheckGroup(16, 'iApply', 'pdlCommand')

" Level 1 script bodies can begin with comments, including a literal quote.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/nested-comments.pdl')
call setline(1, ['iProc run {mode} {if {$mode} {# "iWrite',
      \ '  iApply', '} else { # iReset', '  iRead r 0', '}}', 'iReset'])
call CheckGroup(1, 'iWrite', 'tclComment')
call CheckGroup(2, 'iApply', 'pdlCommand')
call CheckGroup(3, 'iReset', 'tclComment')
call CheckGroup(4, 'iRead', 'pdlCommand')
call CheckGroup(6, 'iReset', 'pdlCommand')
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/control-blocks.pdl')
for header in ['if {$mode} then', 'if {${mode}}', 'if {[expr {$n > 0}]}',
      \ '} elseif {$other}', 'while {$n > 0}',
      \ 'foreach r {first second}', 'foreach r $regs',
      \ 'for {set i 0} {$i < 3} {incr i}', 'proc setup {arg}',
      \ 'namespace eval Demo', 'catch', 'try', '} on error {message options}',
      \ '} trap {MY ERROR} {msg opts}', '} finally']
  let n = line('$')
  call setline(n, ['  ' . header . ' { # iWrite \', '  iRead', '  iApply', '}', ''])
  call CheckGroup(n, 'iWrite', 'tclComment')
  call CheckGroup(n+1, 'iRead', 'tclComment')
  call CheckGroup(n+2, 'iApply', 'pdlCommand')
endfor
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/script-comments.pdl')
for header in ['lmap r $regs', 'foreach a $as b $bs', 'dict for {k v} $d',
      \ 'dict map {k v} $d', 'dict with d', 'dict with d sub key',
      \ 'dict update d k v', 'dict update d k v j u',
      \ 'dict filter $d script {k v}']
  let n = line('$')
  call setline(n, [header . ' {# "iRead', '  iWrite r 1', '}', 'iApply', ''])
  call CheckGroup(n, 'iRead', 'tclComment')
  call CheckGroup(n+1, 'iWrite', 'pdlCommand')
  call CheckGroup(n+3, 'iApply', 'pdlCommand')
endfor
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/dict-filters.pdl')
call setline(1, ['dict filter $d key iWrite; iApply', 'dict filter $d value {# iWrite}; iApply',
      \ 'dict filter $d script {k v} {iRead r 1; iApply}',
      \ 'iCall f [dict map {k v} $d {# "iRead', '  iGetStatus}] iWrite; iApply'])
for row in [1, 2]
  call CheckGroup(row, 'iWrite', '')
  call CheckGroup(row, 'iApply', 'pdlCommand')
endfor
call CheckGroup(3, 'iRead', 'pdlCommand')
call CheckGroup(4, 'iRead', 'tclComment')
call CheckGroup(5, 'iGetStatus', 'pdlCommand')
call CheckGroup(5, 'iWrite', 'pdlName')
call CheckGroup(5, 'iApply', 'pdlCommand')
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/switch-bodies.pdl')
call setline(1, ['switch -nocase $mode {', '  iRead -', '  iWrite {# "iReset',
      \ '    if {$ok} {iApply}', '    iRead r 0', '  }', '  default { # iApply',
      \ '    iWrite r 1', '  }', '}', 'iReset',
      \ 'switch -- $mode {on {# "iWrite', '  iApply}}', 'iRead r 0',
      \ 'switch -- $mode {off {iApply} {# literal} {iReset}}',
      \ 'switch -- $mode 0 {# "iRead', '  iWrite r 1} default {iApply}', 'iReset'])
call CheckGroup(1, '-nocase', 'tcltkSwitch')
call CheckGroup(2, 'iRead', '')
call CheckGroup(3, 'iWrite', '')
call CheckGroup(3, 'iReset', 'tclComment')
call CheckGroup(4, 'iApply', 'pdlCommand')
call CheckGroup(5, 'iRead', 'pdlCommand')
call CheckGroup(7, 'iApply', 'tclComment')
call CheckGroup(8, 'iWrite', 'pdlCommand')
call CheckGroup(11, 'iReset', 'pdlCommand')
call CheckGroup(12, 'iWrite', 'tclComment')
call CheckGroup(13, 'iApply', 'pdlCommand')
call CheckGroup(14, 'iRead', 'pdlCommand')
call CheckGroup(15, 'iReset', 'pdlCommand')
call CheckGroup(16, 'iRead', 'tclComment')
call CheckGroup(17, 'iWrite', 'pdlCommand')
call CheckGroup(17, 'iApply', 'pdlCommand')
call CheckGroup(18, 'iReset', 'pdlCommand')
call setline(19, ['catch_output {switch $m {0 {iApply} default {iReset}}} -tee; iRead r',
      \ 'switch -regexp -matchvar vars -- $m {{0;1} - {2\{3} {iApply} default {iReset}}',
      \ 'switch -- $m {iRead {iScan tap 8 -si {0xAB}} iApply {iReset}}'])
call CheckGroup(19, '-tee', 'pdlShellOption')
call CheckGroup(19, 'iRead', 'pdlCommand')
call CheckGroup(20, 'iApply', 'pdlCommand')
call CheckGroup(20, 'iReset', 'pdlCommand')
call CheckGroup(21, 'iRead', '')
call CheckGroup(21, '0xAB', 'pdlNumber')
call CheckGroup(21, 'iApply', '')
call CheckGroup(21, 'iReset', 'pdlCommand')
call setline(22, ['dict map {iRead iWrite} $d {iApply}',
      \ 'dict for {iRead iWrite} [dict get $d k] {iApply}',
      \ 'foreach iRead {iWrite iReset} {iApply}',
      \ 'lmap iRead [list iWrite] {iApply}'])
for row in range(22, 25)
  call CheckGroup(row, 'iRead', row < 24 ? 'pdlMessage' : '')
  call CheckGroup(row, 'iApply', 'pdlCommand')
endfor
call CheckGroup(23, 'dict get', 'tclCommand')
call CheckGroup(24, 'iWrite', 'pdlMessage')
call CheckGroup(25, 'list', 'tclCommand')
call setline(26, ['switch $m 0 {iApply}', 'iNote {iReset}', 'switch $m 1 {iRead r 0}',
      \ '', 'iReset -sync', 'switch $m 2 {iRead r 1}', 'iPrefix -'])
call CheckGroup(27, 'iNote', 'pdlCommand')
call CheckGroup(27, 'iReset', 'pdlMessage')
call CheckGroup(30, 'iReset', 'pdlCommand')
call CheckGroup(30, '-sync', 'pdlOption')
call CheckGroup(32, 'iPrefix', 'pdlCommand')
call CheckGroup(32, '-', 'pdlPrefixReset')
call setline(33, ['switch $m 0 {iApply} \', '  iRead {iReset}',
      \ '# {iWrite}', 'switch $m {0 {iApply}', '  iRead {iReset}}'])
for row in [34, 37]
  call CheckGroup(row, 'iRead', '')
  call CheckGroup(row, 'iReset', 'pdlCommand')
endfor
call CheckGroup(35, 'iWrite', 'tclComment')
" IEEE 8.2. An argument with spaces is still one Tcl word. A quote in the
" first comment of the following script must not consume later commands.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/script-headers.pdl')
let headers = ['if "$x > 0" then', 'if {0} {} elseif "$x == 1"', 'while "$x > 0"',
      \ 'foreach v "a b"', 'lmap v a\ b', 'foreach_in_collection v "a b"',
      \ 'dict filter "a b" script {k v}', 'switch -- "a b" iWrite',
      \ 'switch -- {a b} a\ b', 'if [expr [llength $l]]', 'if "[iGetStatus] == 1"']
let lines = []
for header in headers
  call extend(lines, [header . ' {# "iRead', '  iApply', '}; iReset'])
endfor
call setline(1, lines)
for row in range(1, len(lines), 3)
  call CheckGroup(row, 'iRead', 'tclComment')
  call CheckGroup(row + 1, 'iApply', 'pdlCommand')
  call CheckGroup(row + 2, 'iReset', 'pdlCommand')
endfor
call CheckGroup(search('iWrite', 'nw'), 'iWrite', '')
call CheckGroup(search('iGetStatus', 'nw'), 'iGetStatus', 'pdlCommand')
" Nested substitutions in the generated Tessent missing-register loop.
call append('$', 'foreach k [lsort [array names missing_registers]] {iApply}')
call CheckGroup(line('$'), '[lsort', 'tclEmbeddedStatement')
call CheckGroup(line('$'), '[array', 'tclEmbeddedStatement')
call CheckGroup(line('$'), 'iApply', 'pdlCommand')
" An escaped opening brace is part of a bare word, not a braced list.
let first = line('$') + 1
call append('$', ['dict with \{ {iApply}', 'iRead r 0',
      \ 'foreach v \\\{ {iApply}', 'iRead r 1',
      \ 'dict with a\ \{ {iApply}', 'iRead r 2'])
for row in range(first, line('$'), 2)
  call CheckGroup(row, 'iApply', 'pdlCommand')
  call CheckGroup(row + 1, 'iRead', 'pdlCommand')
endfor
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/substitution-comments.pdl')
call setline(1, ['set data [# iWrite', '  iGetStatus]', 'iApply',
      \ 'iNote "value [ # ] iRead', '  iGetStatus; # iWrite',
      \ '  # iApply', '  iGetStatus] ok"', 'iReset',
      \ 'iNote {if {$mode} {# iWrite}}', 'iCall f {# iRead}',
      \ 'set data {# iReset}', 'puts {# data}; iApply',
      \ 'iNote "if {1} {# iRead}"', 'iWrite if iApply; iReset'])
call CheckGroup(1, 'iWrite', 'tclComment')
call CheckGroup(2, 'iGetStatus', 'pdlCommand')
call CheckGroup(3, 'iApply', 'pdlCommand')
call CheckGroup(4, 'iRead', 'tclComment')
call CheckGroup(5, 'iGetStatus', 'pdlCommand')
call CheckGroup(5, 'iWrite', 'tclComment')
call CheckGroup(6, 'iApply', 'tclComment')
call CheckGroup(7, 'iGetStatus', 'pdlCommand')
call CheckGroup(7, 'ok', 'tclString')
call CheckGroup(8, 'iReset', 'pdlCommand')
call CheckGroup(9, 'iWrite', 'pdlMessage')
call CheckGroup(10, 'iRead', 'pdlMessage')
call CheckGroup(11, 'iReset', 'pdlMessage')
call CheckGroup(12, 'iApply', 'pdlCommand')
call CheckGroup(13, 'iRead', 'tclString')
call CheckGroup(14, 'if', 'pdlName')
call CheckGroup(14, 'iApply', 'pdlName')
call CheckGroup(14, 'iReset', 'pdlCommand')
call setline(15, ['if {$go} \', '  {# iWrite', '  iRead r', '}',
      \ 'iNote "\[# iReset"', 'iApply'])
call CheckGroup(16, 'iWrite', 'tclComment')
call CheckGroup(17, 'iRead', 'pdlCommand')
call CheckGroup(19, 'iReset', 'tclString')
call CheckGroup(20, 'iApply', 'pdlCommand')
call setline(21, ['iCall f [# ] "iWrite', '  iGetStatus] iReset; iApply',
      \ 'iCall f [', '  # iWrite', '  iGetStatus] iRead',
      \ 'puts {if {$ok} {# text}}; iApply', 'list { [# text] }; iReset'])
call CheckGroup(21, 'iWrite', 'tclComment')
call CheckGroup(22, 'iGetStatus', 'pdlCommand')
call CheckGroup(22, 'iReset', 'pdlName')
call CheckGroup(22, 'iApply', 'pdlCommand')
call CheckGroup(24, 'iWrite', 'tclComment')
call CheckGroup(25, 'iRead', 'pdlName')
call CheckGroup(26, 'text', 'pdlMessage')
call CheckGroup(26, 'iApply', 'pdlCommand')
call CheckGroup(27, 'text', 'pdlMessage')
call CheckGroup(27, 'iReset', 'pdlCommand')
let saved_col = &l:synmaxcol
setlocal synmaxcol=0
call setline(28, ['if {' . repeat('$ok && ', 3000) . '1} {# iWrite', '  iApply', '}'])
call CheckGroup(28, 'iWrite', 'tclComment')
call CheckGroup(29, 'iApply', 'pdlCommand')
let &l:synmaxcol = saved_col

" A continued argument can start with a literal #. A semicolon starts a command.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/hash-arguments.pdl')
call setline(1, ['iNote -comment \', '  #value; iApply',
      \ 'iCall f \', '#iRead iWrite; iReset',
      \ 'iSetFail \', '#value -quit', 'iCall f #iRead iWrite; iReset',
      \ 'iRead r 0; \', '  # iApply', 'iRead ctrl 0'])
call CheckGroup(2, 'value', 'pdlBareMessage')
call CheckGroup(2, 'iApply', 'pdlCommand')
call CheckGroup(4, 'iRead', '')
call CheckGroup(4, 'iWrite', 'pdlName')
call CheckGroup(4, 'iReset', 'pdlCommand')
call CheckGroup(6, '-quit', 'pdlOption')
call CheckGroup(7, 'iRead', '')
call CheckGroup(7, 'iWrite', 'pdlName')
call CheckGroup(9, 'iApply', 'tclComment')
call CheckGroup(10, 'iRead', 'pdlCommand')

" A continuation within a command supplies whitespace before a hash argument.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/hash-words.pdl')
for header in ['set msg', 'puts', 'return -level 0', 'append message', 'lappend values']
  let n = line('$')
  call setline(n, [header . ' \', '  #iRead; iApply', header . " \\\r",
        \ '  \', '#iWrite; iReset', ''])
  call CheckGroup(n, '\', 'tclLineContinue')
  call CheckGroup(n+1, 'iRead', '')
  call CheckGroup(n+1, 'iApply', 'pdlCommand')
  call CheckGroup(n+4, 'iWrite', '')
  call CheckGroup(n+4, 'iReset', 'pdlCommand')
endfor
call setline(1, ['iRead r; \', ' # iWrite; iApply', '  \', '# iApply',
      \ 'set x \\', ' # iReset', 'iRead r 1', 'set x [\', ' # iWrite', ' iGetStatus]'])
" Drop cached continuation state from the puts and return lines replaced above.
syntax sync fromstart
for row in [2, 4, 6, 9]
  call CheckGroup(row, '#', 'tclComment')
endfor
call CheckGroup(7, 'iRead', 'pdlCommand')
call CheckGroup(10, 'iGetStatus', 'pdlCommand')

" Level 1 uses Tcl separators. K05-levelone and K05-tcl-between use VT.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/tcl-boundaries.pdl')
for gap in ["\x0b", "\x0c", "\r"]
  call setline(1, [gap . '# iWrite', 'iApply;' . gap . '# iRead',
        \ 'iProc p {} {' . gap . '# iReset', '  iApply', '}',
        \ 'set status [' . gap . '# iWrite', '  iGetStatus]',
        \ 'iCall' . gap . 'iRead' . gap . 'iWrite', 'iReset' . gap . '-sync',
        \ 'iNote {keep' . gap . '# iApply}', 'iReset',
        \ join(['iScan', 'si', '4', '-si', '{0xF}'], gap),
        \ join(['iPDLLevel', '-level', '1'], gap),
        \ join(['iNote', '-status', 'iApply'], gap),
        \ join(['iCall', 'f', '"iWrite"', 'iApply'], gap),
        \ join(['iPrefix', '-'], gap), join(['get_icl_scope', '-iCall'], gap),
        \ join(['getenv', 'FLAG', '-default', '0'], gap)])
  call CheckGroup(1, 'iWrite', 'tclComment')
  call CheckGroup(2, 'iRead', 'tclComment')
  call CheckGroup(3, 'iReset', 'tclComment')
  call CheckGroup(4, 'iApply', 'pdlCommand')
  call CheckGroup(6, 'iWrite', 'tclComment')
  call CheckGroup(7, 'iGetStatus', 'pdlCommand')
  call CheckGroup(8, 'iRead', 'pdlProcedure')
  call CheckGroup(8, 'iWrite', 'pdlName')
  call CheckGroup(9, '-sync', 'pdlOption')
  call CheckGroup(10, 'iApply', 'pdlMessage')
  call CheckGroup(11, 'iReset', 'pdlCommand')
  call CheckGroup(12, '0xF', 'pdlNumber')
  call CheckGroup(13, '-level', 'pdlLevelOption')
  call CheckGroup(14, 'iApply', 'pdlBareMessage')
  call CheckGroup(15, 'iWrite', 'tclString')
  call CheckGroup(15, 'iApply', 'pdlName')
  call CheckGroup(16, '-', 'pdlPrefixReset')
  call CheckGroup(17, '-iCall', 'pdlOption')
  call CheckGroup(18, '-default', 'pdlShellOption')
endfor

" A braced argument expansion is list data, even when it contains a script.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/expansions.pdl')
call setline(1, ['iNote {*}{-status {iRead}}; iApply',
      \ 'iSetFail {*}{message -quit}; iReset', 'iReset {*}{-sync}; iApply',
      \ 'set s [iGetStatus {*}{-clear}]; iReset',
      \ 'iCall f {*}{iApply $literal} iWrite', 'iNote {*}; iReset'])
call CheckGroup(1, 'iRead', 'pdlMessage')
call CheckGroup(2, '-quit', 'pdlMessage')
call CheckGroup(3, '-sync', 'pdlMessage')
call CheckGroup(4, '-clear', 'pdlMessage')
call CheckGroup(5, '$literal', 'pdlMessage')
call CheckGroup(5, 'iWrite', 'pdlName')
call CheckGroup(1, 'iApply', 'pdlCommand')
call CheckGroup(2, 'iReset', 'pdlCommand')
call CheckGroup(3, 'iApply', 'pdlCommand')
call CheckGroup(4, 'iReset', 'pdlCommand')
call CheckGroup(6, 'iReset', 'pdlCommand')
" An expansion may itself supply the command or an entire iProc definition.
call setline(7, ['{*}{iClock clk}', 'iProc {*}{p {} {iWrite r 1}}'])
call CheckGroup(7, 'iClock', 'pdlCommand')
call CheckGroup(8, 'iWrite', 'pdlCommand')
call setline(9, ['iPDLLevel {*}"1\', '  -version STD_1687_2014"',
      \ 'iCall f {*}"$arg iApply" iWrite; iReset',
      \ 'iNote {*}"-comment [iGetStatus] iRead"; iApply'])
call CheckGroup(10, '-version', 'tclString')
call CheckGroup(10, 'STD_1687_2014', 'tclString')
call CheckGroup(11, '$arg', 'tclVarRef')
call CheckGroup(11, 'iApply', 'tclString')
call CheckGroup(11, 'iWrite', 'pdlName')
call CheckGroup(11, 'iReset', 'pdlCommand')
call CheckGroup(12, 'iGetStatus', 'pdlCommand')
call CheckGroup(12, 'iRead', 'tclString')
call CheckGroup(12, 'iApply', 'pdlCommand')

" The editor's Tk regions can consume everything up to the end of the line.
call setline(1, ['iProc f {} { variable r; iWrite r 1; iApply }',
      \ 'global message; iRead r 0; iApply', 'puts configure; iReset -sync',
      \ 'set t [iGetStatus]; # iApply', 'iNote "message; iApply"'])
call CheckGroup(1, 'variable', 'tclCommand')
call CheckGroup(1, 'iWrite', 'pdlCommand')
call CheckGroup(1, 'iApply', 'pdlCommand')
call CheckGroup(2, 'iRead', 'pdlCommand')
call CheckGroup(2, 'iApply', 'pdlCommand')
call CheckGroup(3, 'iReset', 'pdlCommand')
call CheckGroup(3, '-sync', 'pdlOption')
call CheckGroup(4, 'iApply', 'tclComment')
call CheckGroup(5, 'iApply', 'tclString')

" Tcl consumes pairs of backslashes before deciding whether ; ends a command.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/escaped-boundaries.pdl')
for count_slashes in range(1, 4)
  let slashes = repeat('\', count_slashes)
  call setline(1, ['set text data' . slashes . ';#tail; iApply',
        \ 'iProc f {} {set text data' . slashes . ';#tail; iReset', '}',
        \ 'set result [set text data' . slashes . ';#tail; iGetStatus', ']',
        \ 'iRead r 0; # iApply'])
  let expected = count_slashes % 2 ? 'pdlCommand' : 'tclComment'
  call CheckGroup(1, 'iApply', expected)
  call CheckGroup(2, 'iReset', expected)
  call CheckGroup(4, 'iGetStatus', expected)
  call CheckGroup(6, 'iApply', 'tclComment')
endfor

" Control blocks also occur in command substitutions and continued headers.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/nested-control.pdl')
call setline(1, ['iCall f [if {1} {# "iRead', '  iGetStatus}] iWrite; iApply',
      \ 'iReset', 'iNote "status [if {$ok} { # ] iApply',
      \ '  iGetStatus}] ok"', 'if \', '  {$ok} {# "iRead', '  iApply', '}',
      \ 'foreach r \', '  {first second} { # iRead', '  iWrite $r 1', '}'])
call CheckGroup(1, 'if', 'tclConditional')
call CheckGroup(1, 'iRead', 'tclComment')
call CheckGroup(2, 'iGetStatus', 'pdlCommand')
call CheckGroup(2, 'iWrite', 'pdlName')
call CheckGroup(2, 'iApply', 'pdlCommand')
call CheckGroup(3, 'iReset', 'pdlCommand')
call CheckGroup(4, 'iApply', 'tclComment')
call CheckGroup(5, 'iGetStatus', 'pdlCommand')
call CheckGroup(5, 'ok', 'tclString')
call CheckGroup(6, '\', 'tclLineContinue')
call CheckGroup(7, 'iRead', 'tclComment')
call CheckGroup(8, 'iApply', 'pdlCommand')
call CheckGroup(11, 'iRead', 'tclComment')
call CheckGroup(12, 'iWrite', 'pdlCommand')
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/nested-brackets.pdl')
call setline(1, ['iNote "[set x [# iRead', '  iGetStatus]; iApply] tail"',
      \ 'iCall f [set x [# iRead', '  iGetStatus]] iReset; iApply',
      \ 'puts \', '  {# "iRead}; iApply', 'iReset',
      \ 'list \', '  {# "iRead}; iApply', 'iReset'])
for i in [1, 3]
  call CheckGroup(i, 'iRead', 'tclComment')
  call CheckGroup(i+1, 'iGetStatus', 'pdlCommand')
  call CheckGroup(i+1, 'iApply', 'pdlCommand')
endfor
call CheckGroup(2, 'tail', 'tclString')
call CheckGroup(4, 'iReset', 'pdlName')
for i in [5, 8]
  call CheckGroup(i, '\', 'tclLineContinue')
  call CheckGroup(i+1, 'iRead', 'pdlMessage')
  call CheckGroup(i+1, 'iApply', 'pdlCommand')
  call CheckGroup(i+2, 'iReset', 'pdlCommand')
endfor

execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/list-and-loop.pdl')
call setline(1, ['set x [list catch {# iRead}]; iApply',
      \ 'set x [list {a b} if {1} {# iRead}]; iReset',
      \ 'for {# "iRead', '  set i 0} {$i < 1} {incr i} {iApply}', 'iReset',
      \ 'for {set i 0} {$i < 1} {# "iRead', '  incr i} {iApply}', 'iReset'])
call CheckGroup(1, 'iRead', 'pdlMessage')
call CheckGroup(1, 'iApply', 'pdlCommand')
call CheckGroup(2, 'iRead', 'pdlMessage')
call CheckGroup(2, 'iReset', 'pdlCommand')
for i in [3, 6]
  call CheckGroup(i, 'iRead', 'tclComment')
  call CheckGroup(i+1, 'iApply', 'pdlCommand')
  call CheckGroup(i+2, 'iReset', 'pdlCommand')
endfor

" A continued quote at column one still supports Tcl substitutions.
call setline(1, ['iNote -comment \', '"$name [iGetStatus] iRead \[iWrite\]"',
      \ 'iWrite r \', '"$value"', 'iScan tap 4 -si \', '"0b01 $bits"', 'iApply'])
call CheckGroup(2, '$name', 'tclVarRef')
call CheckGroup(2, 'iGetStatus', 'pdlCommand')
call CheckGroup(2, 'iRead', 'tclString')
call CheckGroup(2, 'iWrite', 'tclString')
call CheckGroup(4, '$value', 'tclVarRef')
call CheckGroup(6, '$bits', 'tclVarRef')
call CheckGroup(7, 'iApply', 'pdlCommand')

" IEEE 8.2. A braced Tcl assignment contains literal data, even on several lines.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/assignments.pdl')
call setline(1, ['set payload {iWrite r 0x1; # -hex', '  $name [iApply] {iRead} \} }',
      \ 'iApply', 'set result [iGetReadData r -hex]',
      \ 'set iWrite "value $arg [iGetStatus]"', 'set ::ns::data {# iReset}',
      \ 'iWrite set iRead; iApply', 'iNote -comment "set x {iRead}"',
      \ 'set body {iProc bogus {} {iApply}}; iReset'])
call CheckGroup(1, 'set', 'tclCommand')
call CheckGroup(1, 'iWrite', 'pdlMessage')
call CheckGroup(1, '0x1', 'pdlMessage')
call CheckGroup(1, '-hex', 'pdlMessage')
call CheckGroup(2, '$name', 'pdlMessage')
call CheckGroup(2, 'iApply', 'pdlMessage')
call CheckGroup(2, 'iRead', 'pdlMessage')
call CheckGroup(3, 'iApply', 'pdlCommand')
call CheckGroup(4, 'iGetReadData', 'pdlCommand')
call CheckGroup(4, '-hex', 'pdlOption')
call assert_notequal('pdlCommand', synIDattr(synID(5, 5, 1), 'name'))
call CheckGroup(5, '$arg', 'tclVarRef')
call CheckGroup(5, 'iGetStatus', 'pdlCommand')
call CheckGroup(6, 'iReset', 'pdlMessage')
call CheckGroup(7, 'set', 'pdlName')
call CheckGroup(7, 'iRead', 'pdlName')
call CheckGroup(8, 'iRead', 'tclString')
call CheckGroup(9, 'iApply', 'pdlMessage')
call CheckGroup(9, 'iReset', 'pdlCommand')
call setline(10, ['set name iWrite; iApply', 'set p -sync; iRead r 1',
      \ 'set table(iRead) iScan; iReset', 'set v \', '  iCall; iApply',
      \ 'set v on', 'set v [iGetStatus -clear]'])
call CheckGroup(10, 'iWrite', '')
call CheckGroup(10, 'iApply', 'pdlCommand')
call CheckGroup(11, '-sync', '')
call CheckGroup(11, 'iRead', 'pdlCommand')
call CheckGroup(12, 'iScan', '')
call CheckGroup(12, 'iReset', 'pdlCommand')
call CheckGroup(14, 'iCall', '')
call CheckGroup(14, 'iApply', 'pdlCommand')
call CheckGroup(15, 'on', 'tclBoolean')
call CheckGroup(16, 'iGetStatus', 'pdlCommand')
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/continued-set.pdl')
call setline(1, ['set table(key) {iWrite r 0xF}', 'set text \', '  {iApply}',
      \ 'set \', '  result {iReset}', 'set data \', '  "$arg [iGetStatus]"',
      \ 'set table($key) {iRead}', 'iApply'])
call CheckGroup(1, 'iWrite', 'pdlMessage')
call CheckGroup(2, '\', 'tclLineContinue')
call CheckGroup(3, 'iApply', 'pdlMessage')
call CheckGroup(5, 'iReset', 'pdlMessage')
call CheckGroup(7, '$arg', 'tclVarRef')
call CheckGroup(7, 'iGetStatus', 'pdlCommand')
call CheckGroup(8, '$key', 'tclVarRef')
call CheckGroup(8, 'iRead', 'pdlMessage')
call CheckGroup(9, 'iApply', 'pdlCommand')

" Grouped Tcl arguments end at their delimiter. Resume the same argument list.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/grouped-arguments.pdl')
call setline(1, ['iCall foo {iRead {iWrite} $arg} iReset; iApply',
      \ 'iCall foo "iRead $arg [iGetStatus]" iWrite',
      \ 'iCall foo [iGetReadData r -hex] iRead',
      \ 'iCall foo [iGetReadData r[7:0] -hex] iMerge',
      \ 'iWrite {iRead} iApply', 'iCall foo {iRead}', 'iReset',
      \ 'iProc foo {one {two iWrite}} { iApply }',
      \ 'iCall foo "iRead" {iReset} iApply', 'iRead r 0xF'])
call CheckGroup(1, 'iRead', 'pdlMessage')
call CheckGroup(1, 'iWrite', 'pdlMessage')
call CheckGroup(1, '$arg', 'pdlMessage')
call CheckGroup(1, 'iReset', 'pdlName')
call CheckGroup(1, 'iApply', 'pdlCommand')
call CheckGroup(2, 'iRead', 'tclString')
call CheckGroup(2, '$arg', 'tclVarRef')
call CheckGroup(2, 'iGetStatus', 'pdlCommand')
call CheckGroup(2, 'iWrite', 'pdlName')
call CheckGroup(3, 'iGetReadData', 'pdlCommand')
call CheckGroup(3, '-hex', 'pdlOption')
call CheckGroup(3, 'iRead', 'pdlName')
call CheckGroup(4, '-hex', 'pdlOption')
call CheckGroup(4, 'iMerge', 'pdlName')
call CheckGroup(5, 'iRead', 'pdlMessage')
call CheckGroup(5, 'iApply', 'pdlName')
call CheckGroup(7, 'iReset', 'pdlCommand')
call CheckGroup(8, 'iWrite', 'pdlName')
call CheckGroup(8, 'iApply', 'pdlCommand')
call CheckGroup(9, 'iReset', 'pdlMessage')
call CheckGroup(9, 'iApply', 'pdlName')
call CheckGroup(10, 'iRead', 'pdlCommand')
call setline(1, ['iCall "foo" {iRead} iApply', 'iCall {foo} {iRead} iApply',
      \ 'iCall "foo" {iRead "literal} iApply', 'iWrite r 1', 'iReset'])
call CheckGroup(1, 'foo', 'tclString')
call CheckGroup(2, 'foo', 'pdlMessage')
for i in range(1, 3)
  call CheckGroup(i, 'iRead', 'pdlMessage')
  call CheckGroup(i, 'iApply', 'pdlName')
endfor
call CheckGroup(3, '"literal', 'pdlMessage')
call CheckGroup(4, 'iWrite', 'pdlCommand')
call CheckGroup(5, 'iReset', 'pdlCommand')
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/computed-arguments.pdl')
call setline(1, ['iCall run [expr {$n+1}] {iRead} iApply',
      \ 'iCall run [list foo bar] {iRead "literal} iReset', 'iWrite r 1'])
call CheckGroup(1, 'expr', 'tclCommand')
call CheckGroup(1, '$n', 'tclVarRef')
call CheckGroup(1, 'iRead', 'pdlMessage')
call CheckGroup(1, 'iApply', 'pdlName')
call CheckGroup(2, 'list', 'tclCommand')
call CheckGroup(2, '"literal', 'pdlMessage')
call CheckGroup(2, 'iReset', 'pdlName')
call CheckGroup(3, 'iWrite', 'pdlCommand')
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/computed-formals.pdl')
call setline(1, ['iProc run $formals { # iRead r', '  iApply', '}',
      \ 'iProc fill {{arg "0"}} {# iRead r', '  iReset', '}',
      \ 'iProc init "argument" {# iApply', '  iRead r', '}'])
call CheckGroup(1, '$formals', 'tclVarRef')
call CheckGroup(1, 'iRead', 'tclComment')
call CheckGroup(2, 'iApply', 'pdlCommand')
call CheckGroup(4, 'arg', 'pdlName')
call CheckGroup(4, '"0"', 'tclString')
call CheckGroup(4, 'iRead', 'tclComment')
call CheckGroup(5, 'iReset', 'pdlCommand')
call CheckGroup(7, 'argument', 'tclString')
call CheckGroup(7, 'iApply', 'tclComment')
call CheckGroup(8, 'iRead', 'pdlCommand')

" Level-1 defaults are Tcl list data, including # and semicolons.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/default-text.pdl')
for value in ['"#abc"', '"a;b"', '#abc', 'a;b', '#"', 'a"b', '"[unclosed"', '{outer {nested}}',
      \ '{escaped \} text}', '{escaped \{ text}', 'escaped\}text']
  let n = line('$')
  call setline(n, ['iProc f {{arg ' . value . '}} {# "iRead', '  iApply', '}', 'iReset', ''])
  call CheckGroup(n, 'arg', 'pdlName')
  call CheckGroup(n, 'iRead', 'tclComment')
  call CheckGroup(n+1, 'iApply', 'pdlCommand')
  call CheckGroup(n+3, 'iReset', 'pdlCommand')
endfor

" Only an unpaired final backslash continues a Tcl comment.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/comment-continuations.pdl')
for start in ['# comment ', 'iApply; # comment ', 'iProc run {} { # comment ']
  let close = start =~# '^iProc' ? ['}'] : []
  for slashes in range(1, 4)
    let n = line('$')
    call setline(n, [start . repeat('\', slashes), 'iWrite r 1', 'iReset'] + close + [''])
    call CheckGroup(n, 'comment', 'tclComment')
    call CheckGroup(n+1, 'iWrite', slashes % 2 ? 'tclComment' : 'pdlCommand')
    call CheckGroup(n+2, 'iReset', 'pdlCommand')
  endfor
endfor

execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/times.pdl')
for unit in ['as', 'fs', 'ps', 'ns', 'us', 'ms', 's']
  call setline(1, 'iRunLoop -time 1.0' . unit . ';')
  call CheckGroup(1, '1.0', 'pdlNumber')
  call CheckGroup(1, 's;', 'pdlNumber')
endfor
call setline(1, ['iRunLoop -time 1.0e-3s', 'iRunLoop -time 400ns',
      \ 'iNote "1.0ms"', '# 400ns', 'iRunLoop -time 12nsuffix'])
call CheckGroup(1, 'e-3s', 'pdlNumber')
call CheckGroup(2, 'ns', 'pdlNumber')
call CheckGroup(3, '1.0ms', 'tclString')
call CheckGroup(4, '400ns', 'tclComment')
call CheckGroup(5, 'nsuffix', '')

" Tessent iRunLoop example 3 uses uppercase E with both exponent signs.
call setline(1, ['iRunLoop -time 4.56E+2ns; iApply', 'iRunLoop -time 5.67E-1us',
      \ 'iNote "4.56E+2ns"', '# 5.67E-1us', 'iRunLoop -time 4.56E+2ns_extra'])
call CheckGroup(1, '4.56', 'pdlNumber')
call CheckGroup(1, 'E+', 'pdlNumber')
call CheckGroup(1, 'ns', 'pdlNumber')
call CheckGroup(2, '5.67', 'pdlNumber')
call CheckGroup(2, 'E-', 'pdlNumber')
call CheckGroup(2, 'us', 'pdlNumber')
call CheckGroup(1, 'iApply', 'pdlCommand')
call CheckGroup(3, 'E+', 'tclString')
call CheckGroup(4, 'E-', 'tclComment')
call CheckGroup(5, 'ns_extra', '')

" Grouped IEEE binary and hexadecimal scan data.
call setline(1, ['iScan tap 8 -si "0b1111 xxxx" -so {0xA 5} -stable',
      \ 'iScan tap 16 -so { 0xAB', '  CD } -si "\', '  0b11110000 \', '  0000xxxx"',
      \ 'iApply', 'iNote "0b11 00"', 'iScan tap 4 -so "12 34"',
      \ 'iScan tap 4 -si "0b10 $bits"', 'iScan tap 4 -si {0b01', 'iApply'])
call CheckGroup(1, '0b1111', 'tclString')
call CheckGroup(1, 'xxxx', 'tclString')
call CheckGroup(1, '5}', 'pdlNumber')
call CheckGroup(1, '-stable', 'pdlOption')
call CheckGroup(2, '0xAB', 'pdlNumber')
call CheckGroup(3, 'CD', 'pdlNumber')
call CheckGroup(4, '0b1111', 'tclString')
call CheckGroup(5, '0000xxxx', 'tclString')
call CheckGroup(6, 'iApply', 'pdlCommand')
call CheckGroup(7, '0b11', 'tclString')
call CheckGroup(8, '12', 'tclString')
call CheckGroup(9, '$bits', 'tclVarRef')
call CheckGroup(11, 'iApply', 'pdlCommand')

" Command spellings in static message arguments are literal data.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/messages.pdl')
call setline(1, ['iSetFail iApply -quit; iRead r', 'iNote -status iWrite; iReset',
      \ 'iNote \', '  iCall', 'iSetFail \', 'iRead -quit',
      \ 'iSetFail [iGetStatus] -quit', 'iNote -comment $iRead',
      \ 'iNote -status', 'iApply', 'iWrite iRead iApply', 'iSetFail iRead-failed'])
call CheckGroup(1, 'iApply', 'pdlBareMessage')
call CheckGroup(1, '-quit', 'pdlOption')
call CheckGroup(1, 'iRead', 'pdlCommand')
call CheckGroup(2, '-status', 'pdlOption')
call CheckGroup(2, 'iWrite', 'pdlBareMessage')
call CheckGroup(2, 'iReset', 'pdlCommand')
call CheckGroup(4, 'iCall', 'pdlBareMessage')
call CheckGroup(6, 'iRead', 'pdlBareMessage')
call CheckGroup(7, 'iGetStatus', 'pdlCommand')
call CheckGroup(8, '$iRead', 'tclVarRef')
call CheckGroup(10, 'iApply', 'pdlCommand')
call CheckGroup(11, 'iApply', 'pdlName')
call CheckGroup(12, 'failed', 'pdlBareMessage')
call setline(13, ['iNote -status $name.iRead', 'iSetFail error\ iApply -quit',
      \ 'iNote -comment wait[iGetStatus]iWrite; iApply'])
call CheckGroup(13, '$name', 'tclVarRef')
call CheckGroup(13, 'iRead', 'pdlBareMessage')
call CheckGroup(14, 'iApply', 'pdlBareMessage')
call CheckGroup(14, '-quit', 'pdlOption')
call CheckGroup(15, 'iGetStatus', 'pdlCommand')
call CheckGroup(15, 'iWrite', 'pdlBareMessage')
call CheckGroup(15, 'iApply', 'pdlCommand')
call setline(16, ['iSetFail iWrite\', '  -quit; iApply'])
call CheckGroup(16, '\', 'tclLineContinue')
call CheckGroup(17, '-quit', 'pdlOption')
call setline(18, ['iSetFail !iApply -quit', 'iSetFail \[iApply\] -quit',
      \ 'iNote x\$iRead', 'iSetFail x\[iRead -quit; iApply', 'iWrite r 0b1'])
call CheckGroup(18, 'iApply', 'pdlBareMessage')
call CheckGroup(19, 'iApply', 'pdlBareMessage')
call CheckGroup(20, '$iRead', 'pdlBareMessage')
call CheckGroup(21, 'iRead', 'pdlBareMessage')
call CheckGroup(21, '-quit', 'pdlOption')
call CheckGroup(22, ' r', '')
" Only iNote takes a tag, and only before the message.
call setline(23, ['iSetFail -iApply -quit; iReset', 'iSetFail -status -quit',
      \ 'iNote -status -comment; iRead r', 'iNote \', '-comment \', '-iWrite',
      \ 'iSetFail #error[iGetStatus]iWrite -quit', 'iNote #iRead; # iApply',
      \ 'iNote -comment -status; iApply', 'iSetFail \', '-iRead -quit',
      \ 'iNote -iWrite; iApply', 'iNote -status -quit; iReset',
      \ 'iNote -status-iApply; iReset', 'iNote \', '-comment-iRead; iApply'])
call CheckGroup(23, 'iApply', 'pdlBareMessage')
call CheckGroup(23, '-quit', 'pdlOption')
call CheckGroup(23, 'iReset', 'pdlCommand')
call CheckGroup(24, '-status', 'pdlBareMessage')
call CheckGroup(25, '-status', 'pdlOption')
call CheckGroup(25, '-comment', 'pdlBareMessage')
call CheckGroup(25, 'iRead', 'pdlCommand')
call CheckGroup(27, '-comment', 'pdlOption')
call CheckGroup(28, 'iWrite', 'pdlBareMessage')
call CheckGroup(29, '#error', 'pdlBareMessage')
call CheckGroup(29, 'iGetStatus', 'pdlCommand')
call CheckGroup(29, 'iWrite', 'pdlBareMessage')
call CheckGroup(29, '-quit', 'pdlOption')
call CheckGroup(30, '#iRead', 'pdlBareMessage')
call CheckGroup(30, 'iApply', 'tclComment')
call CheckGroup(31, '-status', 'pdlBareMessage')
call CheckGroup(33, '-iRead', 'pdlBareMessage')
call CheckGroup(34, 'iWrite', 'pdlBareMessage')
call CheckGroup(35, '-quit', 'pdlBareMessage')
call CheckGroup(36, 'iApply', 'pdlBareMessage')
call CheckGroup(36, 'iReset', 'pdlCommand')
call CheckGroup(38, 'iRead', 'pdlBareMessage')

" A bare Tcl message can contain ] outside a command substitution.
let row = 39
for cmd in ['iNote', 'iNote -comment', 'iNote -status', 'iSetFail']
  let tail = cmd ==# 'iSetFail' ? ' -quit; iApply' : '; iApply'
  for part in [']', 'wait]', 'wait]]', 'a{b}', 'a}b', 'a\;b]', 'x\ y]', 'a{{b}}', '}tail']
    call setline(row, cmd . ' ' . part . 'iWrite' . tail)
    call CheckGroup(row, 'iWrite', 'pdlBareMessage')
    call CheckGroup(row, 'iApply', 'pdlCommand')
    if cmd ==# 'iSetFail'
      call CheckGroup(row, '-quit', 'pdlOption')
    endif
    let row += 1
  endfor
  call setline(row, [cmd . ' \', ']$name[iGetStatus]iRead' . tail,
        \ 'set v "[iReset; ' . cmd . ' iRead]suffix"; iApply',
        \ 'set v [' . cmd . ' \', '  alert]suffix; iApply',
        \ 'set v [if {1} {' . cmd . ' alert]iWrite}; iReset]suffix; iApply'])
  call CheckGroup(row + 1, ']', 'pdlBareMessage')
  call CheckGroup(row + 1, '$name', 'tclVarRef')
  call CheckGroup(row + 1, 'iGetStatus', 'pdlCommand')
  call CheckGroup(row + 1, 'iRead', 'pdlBareMessage')
  call CheckGroup(row + 2, 'iRead', 'pdlBareMessage')
  call CheckGroup(row + 2, 'suffix', 'tclString')
  call CheckGroup(row + 4, 'alert', 'pdlBareMessage')
  call CheckGroup(row + 4, 'suffix', '')
  call CheckGroup(row + 5, 'iWrite', 'pdlBareMessage')
  call CheckGroup(row + 5, 'iReset', 'pdlCommand')
  call CheckGroup(row + 5, 'iApply', 'pdlCommand')
  let row += 6
endfor
call setline(row, ['iSetFail a{} -quit; iApply', 'set x "[iNote -status a{{b}}]suffix"',
      \ 'set x "[iNote -comment a{b]suffix"', 'if {1} {iNote -status done} else {iWrite r 1}',
      \ 'iNote -status x{$name}[iGetStatus]tail; iApply'])
call CheckGroup(row, '}', 'pdlBareMessage')
call CheckGroup(row, '-quit', 'pdlOption')
call CheckGroup(row + 1, '}]', 'pdlBareMessage')
call CheckGroup(row + 1, 'suffix', 'tclString')
call CheckGroup(row + 2, 'suffix', 'tclString')
call CheckGroup(row + 3, '} else', '')
call CheckGroup(row + 3, 'iWrite', 'pdlCommand')
call CheckGroup(row + 4, '$name', 'tclVarRef')
call CheckGroup(row + 4, 'iGetStatus', 'pdlCommand')
call CheckGroup(row + 4, 'tail', 'pdlBareMessage')
let saved_col = &l:synmaxcol
setlocal synmaxcol=0
call setline(row + 5, ['iNote -status fee$-paid; iApply',
      \ 'iSetFail ' . repeat('x{}', 4096) . 'tail -quit; iApply',
      \ 'iNote -comment ' . repeat('x$a.', 2048) . 'tail; iApply'])
call CheckGroup(row + 5, 'paid', 'pdlBareMessage')
call CheckGroup(row + 6, 'tail', 'pdlBareMessage')
call CheckGroup(row + 6, '-quit', 'pdlOption')
call CheckGroup(row + 7, 'tail', 'pdlBareMessage')
call CheckGroup(row + 7, 'iApply', 'pdlCommand')
let &l:synmaxcol = saved_col

" A closing brace in a bare Tcl word is data outside a braced script.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/closers.pdl')
let row = 1
for cmd in ['iNote', 'iNote -status', 'iNote -comment', 'iSetFail']
  let tail = cmd ==# 'iSetFail' ? ' -quit; iApply' : '; iApply'
  for text in ['a}]tail', 'a}}tail', '}]tail', '}}tail', 'x}}]tail', 'a}\;tail']
    call setline(row, cmd . ' ' . text . tail)
    call CheckGroup(row, '}', 'pdlBareMessage')
    call CheckGroup(row, 'tail', 'pdlBareMessage')
    call CheckGroup(row, 'iApply', 'pdlCommand')
    if cmd ==# 'iSetFail'
      call CheckGroup(row, '-quit', 'pdlOption')
    endif
    let row += 1
  endfor
  call setline(row, ['set s "[if {1} {if {1} {' . cmd . ' text}}]tail"; iApply',
        \ 'set v [' . cmd . ' text}}more]tail; iApply',
        \ 'set v [if {1} {' . cmd . ' x]more}]tail; iApply',
        \ 'if {1} {if {1} {' . cmd . ' text}}; iApply'])
  call CheckGroup(row, 'text', 'pdlBareMessage')
  call CheckGroup(row, 'tail', 'tclString')
  call CheckGroup(row + 1, 'more', 'pdlBareMessage')
  call CheckGroup(row + 1, 'tail', '')
  call CheckGroup(row + 2, 'more', 'pdlBareMessage')
  call CheckGroup(row + 2, 'tail', '')
  call CheckGroup(row + 3, '}}', '')
  for n in range(row, row + 3)
    call CheckGroup(n, 'iApply', 'pdlCommand')
  endfor
  let row += 4
endfor
call setline(row, ['iSetFail \', '  }]$name[iGetStatus]tail -quit; iApply',
      \ 'set x "[iSetFail error}]tail"', 'iCall f 42]}]tail iWrite; iApply',
      \ 'set x "[if {1} {iCall f 42]a}]tail"; iApply',
      \ 'catch_output {iSetFail problem} -output log -tee; iApply'])
call CheckGroup(row + 1, '}', 'pdlBareMessage')
call CheckGroup(row + 1, '$name', 'tclVarRef')
call CheckGroup(row + 1, 'iGetStatus', 'pdlCommand')
call CheckGroup(row + 1, 'tail', 'pdlBareMessage')
call CheckGroup(row + 1, '-quit', 'pdlOption')
call CheckGroup(row + 2, '}', 'pdlBareMessage')
call CheckGroup(row + 2, 'tail', 'tclString')
call CheckGroup(row + 3, 'iWrite', 'pdlName')
call CheckGroup(row + 4, 'tail', 'tclString')
call CheckGroup(row + 5, '-output', 'pdlShellOption')
call CheckGroup(row + 5, '-tee', 'pdlShellOption')
let row += 6
for text in ['}', 'a}', 'a}}', 'a{b}}']
  call setline(row, ['iSetFail ' . text . ' -quit; iApply', 'iNote -comment ' . text . '; iApply',
        \ 'iCall f 42]' . text . ' iWrite; iApply'])
  call CheckGroup(row, '} -quit', 'pdlBareMessage')
  call CheckGroup(row, '-quit', 'pdlOption')
  call CheckGroup(row + 1, '};', 'pdlBareMessage')
  call CheckGroup(row + 2, 'iWrite', 'pdlName')
  let row += 3
endfor
call setline(row, ['iProc check {} {', '  if {$flag} {', '    iNote -comment done}}; iApply',
      \ 'iSetFail next} -quit; iApply'])
call CheckGroup(row + 2, '}}', '')
call CheckGroup(row + 2, 'iApply', 'pdlCommand')
call CheckGroup(row + 3, '} -quit', 'pdlBareMessage')
let row += 4
for text in ['42}', '42}]tail', '-42}}extra', '+0xAF}']
  call setline(row, 'iCall f ' . text . ' iWrite; iApply')
  call CheckGroup(row, text[0] =~# '[+-]' ? text[1:] : text, '')
  call CheckGroup(row, 'iWrite', 'pdlName')
  call CheckGroup(row, 'iApply', 'pdlCommand')
  let row += 1
endfor
call setline(row, ['set x "[iCall f 42} iWrite]tail"; iApply',
      \ 'if {1} {iCall f 42}; iApply', 'set x "[iCall f 42]tail"',
      \ 'iNote -status}]tail; iApply', 'iNote -comment}; iApply',
      \ 'set x "[iNote -status}]tail"; iApply'])
call CheckGroup(row, '42', 'tclEmbeddedStatement')
call CheckGroup(row, 'iWrite', 'pdlName')
call CheckGroup(row, 'tail', 'tclString')
call CheckGroup(row + 1, '42', 'tclNumber')
call CheckGroup(row + 2, '42', 'tclNumber')
call CheckGroup(row + 3, '-status', '')
call CheckGroup(row + 4, '-comment', '')
call CheckGroup(row + 5, '-status', 'tclEmbeddedStatement')
call CheckGroup(row + 5, 'tail', 'tclString')
let row += 6
for script in [['set foo a\ {'], ['set foo a\\\ {'],
      \ ['if {1} { iNote hi; # done }'], ['if {1} {# done }'],
      \ ['if {1} { iNote hi; # {detail} and \} done }'],
      \ ['try {iNote hi} on error {msg opts} {# err', '  iNote failed}']]
  call setline(row, script + ['iSetFail next}]tail -quit; iApply'])
  if script[0] =~# '# .*done'
    call CheckGroup(row, 'done', 'tclComment')
  endif
  let row += len(script)
  call CheckGroup(row, 'tail', 'pdlBareMessage')
  call CheckGroup(row, '-quit', 'pdlOption')
  call CheckGroup(row, 'iApply', 'pdlCommand')
  let row += 1
endfor

call setline(row, ['if {1} {iScan sc 0Xx1}', 'set x [if {1} {list 0b01X}]',
      \ 'if {1} {# ' . repeat('\', 4096) . ' done }; iApply'])
call CheckGroup(row, '0Xx1', 'pdlNumber')
call CheckGroup(row + 1, '0b01X', 'pdlNumber')
let saved_col = &l:synmaxcol
setlocal synmaxcol=0
call CheckGroup(row + 2, 'done', 'tclComment')
call CheckGroup(row + 2, 'iApply', 'pdlCommand')
let &l:synmaxcol = saved_col

" Tessent port values are distinct from targets and IEEE enum names.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/ports.pdl')
call setline(1, ['iForcePort X Z -not_persistent', 'iComparePort [list "TDO"] X',
      \ 'iForcePort \', '  Z \', '  X -after DRSHIFT:DREXIT1',
      \ 'iComparePort {A B} Z; iApply', 'iComparePort $inst.pin[0] X',
      \ 'iWrite X Z', 'iForcePort iRead -release', 'iComparePort Z $value',
      \ 'iForcePort IO', 'X', 'iForcePort "pin" Z', 'iComparePort pin Xsuffix',
      \ 'iForcePort pin 0bz', 'iCall run X Z', 'iNote {iForcePort IO X}'])
call CheckGroup(1, 'X', 'pdlName')
call CheckGroup(1, 'Z', 'pdlPortValue')
call CheckGroup(1, '-not_persistent', 'pdlOption')
call CheckGroup(2, 'TDO', 'tclString')
call CheckGroup(2, 'X', 'pdlPortValue')
call CheckGroup(4, 'Z', 'pdlName')
call CheckGroup(5, 'X', 'pdlPortValue')
call CheckGroup(5, 'DRSHIFT', 'pdlTransition')
call CheckGroup(6, 'Z', 'pdlPortValue')
call CheckGroup(6, 'iApply', 'pdlCommand')
call CheckGroup(7, 'inst', 'tclVarRef')
call CheckGroup(7, 'pin', 'pdlName')
call CheckGroup(7, 'X', 'pdlPortValue')
call CheckGroup(8, 'Z', 'pdlName')
call CheckGroup(9, 'iRead', 'pdlName')
call CheckGroup(9, '-release', 'pdlOption')
call CheckGroup(10, '$value', 'tclVarRef')
call CheckGroup(12, 'X', '')
call CheckGroup(13, 'Z', 'pdlPortValue')
call CheckGroup(14, 'Xsuffix', 'pdlName')
call CheckGroup(15, '0bz', 'pdlNumber')
call CheckGroup(16, 'X', 'pdlName')
call CheckGroup(17, 'X', 'pdlMessage')
call setline(18, ['iForcePort pin\', 'Z', 'iComparePort p "Z" -after DRSHIFT:DREXIT1',
      \ 'iForcePort [get_icl_scope -iCall].pin X', 'iForcePort pin $v; iReset',
      \ 'iForcePort [list "a" "b"] 0bZX -not_persistent'])
call CheckGroup(18, '\', 'tclLineContinue')
call CheckGroup(19, 'Z', 'pdlPortValue')
call CheckGroup(20, 'Z', 'tclString')
call CheckGroup(20, 'DRSHIFT', 'pdlTransition')
call CheckGroup(21, 'pin', 'pdlName')
call CheckGroup(21, 'X', 'pdlPortValue')
call CheckGroup(22, '$v', 'tclVarRef')
call CheckGroup(22, 'iReset', 'pdlCommand')
call CheckGroup(23, '0bZX', 'pdlNumber')
call CheckGroup(23, '-not_persistent', 'pdlOption')
call setline(24, ['iComparePort \', '  "TDO" \', '  X', 'iForcePort pin \', '  ', 'Z'])
call CheckGroup(25, 'TDO', 'tclString')
call CheckGroup(26, 'X', 'pdlPortValue')
call CheckGroup(29, 'Z', '')
call setline(30, ['iComparePort $inst\[0\].pin X -after DRSHIFT:DREXIT1',
      \ 'iForcePort A\ B Z -not_persistent', 'iComparePort arr[0].pin X',
      \ 'iForcePort \[A\] X'])
call CheckGroup(30, 'pin', 'pdlName')
call CheckGroup(30, 'X', 'pdlPortValue')
call CheckGroup(31, 'Z', 'pdlPortValue')
call CheckGroup(32, 'X', 'pdlPortValue')
call CheckGroup(33, 'X', 'pdlPortValue')
" A final vector index must not carry its enclosing argument across a newline.
call setline(34, ['iComparePort A[0]', 'iApply', 'list $inst.pin\[3\]', 'iRead x',
      \ 'list r(7:0)', 'iReset', 'iForcePort pin[0]\', '  Z; iApply'])
call CheckGroup(35, 'iApply', 'pdlCommand')
call CheckGroup(37, 'iRead', 'pdlCommand')
call CheckGroup(39, 'iReset', 'pdlCommand')
call CheckGroup(41, 'Z', 'pdlPortValue')
call CheckGroup(41, 'iApply', 'pdlCommand')
" A closing Tcl bracket before a dot belongs to its command substitution.
call setline(42, ['iForcePort [list TDO].pin Z; iApply', 'iRead r',
      \ 'iComparePort [list [list A B]].iRead X -after DRSHIFT:DREXIT1',
      \ 'iForcePort [list pin[0]].pin Z', 'iComparePort arr[0:1].pin X',
      \ 'iComparePort A[0]suffix X', 'iForcePort X[0][1] Z',
      \ 'iComparePort pin[$bit].sig Z', 'iApply', 'iComparePort [list A][1] Z'])
call CheckGroup(42, 'pin', 'pdlName')
call CheckGroup(42, 'Z', 'pdlPortValue')
call CheckGroup(43, ' r', '')
call CheckGroup(44, 'iRead', 'pdlName')
call CheckGroup(44, 'X', 'pdlPortValue')
call CheckGroup(44, 'DRSHIFT', 'pdlTransition')
call CheckGroup(45, 'Z', 'pdlPortValue')
call CheckGroup(46, 'X', 'pdlPortValue')
call CheckGroup(47, 'X', 'pdlPortValue')
call CheckGroup(48, 'Z', 'pdlPortValue')
call CheckGroup(49, '$bit', 'tclVarRef')
call CheckGroup(49, 'Z', 'pdlPortValue')
call CheckGroup(50, 'iApply', 'pdlCommand')
call CheckGroup(51, 'Z', 'pdlPortValue')
call setline(52, ['iComparePort [list TDO]\[0] Z -after DRSHIFT:DREXIT1',
      \ 'iComparePort TDO\[0].pin Z', 'iForcePort [::list TDO] X',
      \ 'iForcePort [::get_ports TDO].pin Z', 'iApply'])
call CheckGroup(52, 'Z', 'pdlPortValue')
call CheckGroup(52, 'DRSHIFT', 'pdlTransition')
call CheckGroup(53, 'pin', 'pdlName')
call CheckGroup(53, 'Z', 'pdlPortValue')
call CheckGroup(54, 'X', 'pdlPortValue')
call CheckGroup(55, 'Z', 'pdlPortValue')
call CheckGroup(56, 'iApply', 'pdlCommand')

" IEEE 7.5.3 and 8.2. A nested command ends before the vector does.
call setline(57, ['iForcePort r[0:[expr 1]] Z; iApply',
      \ 'iComparePort pin[0x[format %X $bit]] X; iApply',
      \ 'iForcePort bus[$hi:[expr {$lo + 1}]].pin Z; iApply',
      \ 'iComparePort [list pin][0x[format %X 1]:[expr 0]] X; iApply',
      \ 'iForcePort r\[0:[expr 1]] Z; iApply',
      \ 'iCall f [iForcePort r[0:[expr 1]] Z] iScan; iApply',
      \ 'iCall f [list r[0:[expr 1]] iRead] iScan; iApply',
      \ 'list r[0:[expr 1]] iWrite; iApply',
      \ 'iComparePort r[7:[expr {[llength [list $n]] \',
      \ '  - 1}]] X; iApply', 'iReset'])
for n in [57, 59, 61, 62]
  call CheckGroup(n, 'Z', 'pdlPortValue')
endfor
for n in [58, 60, 66]
  call CheckGroup(n, 'X;', 'pdlPortValue')
endfor
for n in range(57, 64) + [66]
  call CheckGroup(n, 'iApply', 'pdlCommand')
endfor
call CheckGroup(58, '0x', 'pdlNumber')
call CheckGroup(58, '$bit', 'tclVarRef')
call CheckGroup(59, 'pin', 'pdlName')
call CheckGroup(62, 'iScan', 'pdlName')
call CheckGroup(63, 'iRead', 'pdlName')
call CheckGroup(63, 'iScan', 'pdlName')
call CheckGroup(64, 'iWrite', 'pdlName')
call CheckGroup(65, 'llength', 'tclCommand')
call CheckGroup(67, 'iReset', 'pdlCommand')
" In a substitution an escaped [ is literal. Only an escaped ] pairs with it.
call setline(68, ['set s "[list pin\[0:[expr 1]] iRead"; iApply',
      \ 'set s "[list pin\[0:1] iWrite"; iApply',
      \ 'set s "[list pin\[0:[expr 1]\] iScan] iReset"; iApply',
      \ 'iWrite r\[0:[expr 1]] iRead; iApply',
      \ 'iForcePort bus\[0:[expr 1]].pin X; iApply',
      \ 'list r\[0:[expr 1]] iWrite; iApply'])
call CheckGroup(68, 'iRead', 'tclString')
call CheckGroup(69, 'iWrite', 'tclString')
call CheckGroup(70, 'iScan', 'pdlName')
call CheckGroup(70, 'iReset', 'tclString')
call CheckGroup(71, 'iRead', 'pdlName')
call CheckGroup(72, 'pin', 'pdlName')
call CheckGroup(72, 'X', 'pdlPortValue')
call CheckGroup(73, 'iWrite', 'pdlName')
for n in range(68, 73)
  call CheckGroup(n, 'iApply', 'pdlCommand')
endfor
call setline(74, ['set s "[iRead r\[0\]] iWrite"; iApply',
      \ 'set s "[iRead r\[0:[expr 1]\]] iWrite"; iApply',
      \ 'set s "[iRead r\[0\] ] iWrite"; iApply',
      \ 'set s "[iForcePort pin] iWrite"; iApply'])
for n in range(74, 77)
  call CheckGroup(n, 'iWrite', 'tclString')
  call CheckGroup(n, 'iApply', 'pdlCommand')
endfor
" A command inside [] can start after a separator, even on a new line.
call setline(78, ['set s "[set x 1; iForcePort pin] iWrite"; iApply',
      \ 'set s "[', '  ::iComparePort pin] iWrite"; iApply',
      \ 'set s "[set x 1; iComparePort pin[0:[expr 1]] X] iWrite"; iApply'])
for n in [78, 80, 81]
  call CheckGroup(n, 'iWrite', 'tclString')
  call CheckGroup(n, 'iApply', 'pdlCommand')
endfor
call CheckGroup(78, 'iForcePort', 'pdlCommand')
call CheckGroup(80, 'iComparePort', 'pdlCommand')
call CheckGroup(81, 'X', 'pdlPortValue')
" A completed or partially typed range must not consume the next command.
call setline(82, ['list r[0:[expr 1]]', 'iReset',
      \ 'iForcePort pin[0:[expr 1]', 'iReset',
      \ 'iComparePort r[0:[expr 1]]', 'iReset',
      \ 'list pin([expr 1])', 'iReset',
      \ 'list pin\[0:[expr 1]\]', 'iReset'])
for n in range(83, 91, 2)
  call CheckGroup(n, 'iReset', 'pdlCommand')
endfor

" Tessent IJTAG 2023.4, PDL Namespaces uses iProcTargetModule.
call setline(1, ['iProcTargetModule iRead -iProcNameSpace iScan', 'iCall I1.R::init'])
call CheckGroup(1, 'iProcTargetModule', 'pdlCommand')
call CheckGroup(1, 'iRead', 'pdlName')
call CheckGroup(1, '-iProcNameSpace', 'pdlOption')
call CheckGroup(1, 'iScan', 'pdlName')
call CheckGroup(2, 'init', 'pdlProcedure')
let commands = ['iForcePort', 'iComparePort', 'iPulseClock', 'iProcTargetModule',
      \ 'iSuspendPdlRetargeting', 'iResumePdlRetargeting', 'iEvent', 'iGoToTapState']
call setline(1, commands)
for i in range(len(commands))
  call CheckGroup(i + 1, commands[i], 'pdlCommand')
endfor
call setline(1, ['iTopProc init {} {', '  iNote "iEvent"', '  # iForcePort', '}'])
call CheckGroup(1, 'iTopProc', 'pdlCommand')
call CheckGroup(1, 'init', 'pdlProcedure')
call CheckGroup(2, 'iEvent', 'tclString')
call CheckGroup(3, 'iForcePort', 'tclComment')
call setline(1, ['iComparePort [list "TDO"] 0bz', 'iForcePort pins 0bzzzz',
      \ 'iGoToTapState IDLE', 'iGoToTapState DRPAUSE', 'iGoToTapState IRPAUSE',
      \ 'iWrite IDLE DRPAUSE', 'iNote "IRPAUSE 0bz"', 'iGoToTapState $state',
      \ 'iGoToTapState \', '  IRPAUSE', 'iGoToTapState', 'IDLE'])
call CheckGroup(1, 'TDO', 'tclString')
call CheckGroup(1, '0bz', 'pdlNumber')
call CheckGroup(2, 'zzzz', 'pdlNumber')
call CheckGroup(3, 'IDLE', 'pdlConstant')
call CheckGroup(4, 'DRPAUSE', 'pdlConstant')
call CheckGroup(5, 'IRPAUSE', 'pdlConstant')
call CheckGroup(6, 'IDLE', 'pdlName')
call CheckGroup(6, 'DRPAUSE', 'pdlName')
call CheckGroup(7, 'IRPAUSE', 'tclString')
call CheckGroup(7, '0bz', 'tclString')
call CheckGroup(8, '$state', 'tclVarRef')
call CheckGroup(9, '\', 'tclLineContinue')
call CheckGroup(10, 'IRPAUSE', 'pdlConstant')
call CheckGroup(12, 'IDLE', '')
call setline(1, ['iGoToTapState "[set state]"', 'iApply', 'iGoToTapState \',
      \ '  "$state"', 'iRead r 1'])
call CheckGroup(1, '"[', 'tclString')
call CheckGroup(1, 'set', 'tclCommand')
call CheckGroup(2, 'iApply', 'pdlCommand')
call CheckGroup(4, '"$', 'tclString')
call CheckGroup(4, '$state', 'tclVarRef')
call CheckGroup(5, 'iRead', 'pdlCommand')

" Tessent Shell v2023.4 iForcePort and iComparePort use SVF state pairs.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/transitions.pdl')
let transitions = split('RESET:IDLE IDLE:DRSELECT DRSELECT:DRCAPTURE DRCAPTURE:DRSHIFT'
      \ . ' DRSHIFT:DREXIT1 DREXIT1:DRPAUSE DRPAUSE:DREXIT2 DREXIT2:DRUPDATE'
      \ . ' DRUPDATE:DRSELECT DRSELECT:IRSELECT IRSELECT:IRCAPTURE IRCAPTURE:IRSHIFT'
      \ . ' IRSHIFT:IREXIT1 IREXIT1:IRPAUSE IRPAUSE:IREXIT2 IREXIT2:IRUPDATE IRUPDATE:IDLE')
call setline(1, map(copy(transitions), '"iForcePort GPIO[3] 0b1 -after " . v:val . "; iApply"'))
for i in range(len(transitions))
  call CheckGroup(i + 1, transitions[i], 'pdlTransition')
  call CheckGroup(i + 1, split(transitions[i], ':')[1], 'pdlTransition')
  call CheckGroup(i + 1, 'iApply', 'pdlCommand')
endfor
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/switch-values.pdl')
call setline(1, ['iComparePort GPIO[3:0] 0b1XX0 -after DRSELECT:DRCAPTURE',
      \ 'iForcePort p 0 -after \', ' {DRSHIFT:DREXIT1', '  DREXIT1:DRUPDATE}',
      \ 'iComparePort p 0 -after "DRSELECT:DRCAPTURE"', 'iForcePort p 1 -after $states',
      \ 'iWrite DRSHIFT IDLE', 'iNote -status "DRSELECT:DRCAPTURE"',
      \ 'iForcePort p 0 -after BAD:IDLE', 'iForcePort p 0 -after RESET:IDLE.bad',
      \ 'iForcePort p 0 -after', 'RESET:IDLE', 'iApply',
      \ 'iWrite ctrl 1 -ignore_when_value_already_present auto',
      \ 'iWrite ctrl 1 -ignore_when_value_already_present \', '  auto; iApply',
      \ 'iWrite auto auto', 'iWrite ctrl 0 -ignore_when_value_already_present "on"',
      \ 'iWrite ctrl 0 -ignore_when_value_already_present automatic'])
call CheckGroup(1, 'DRCAPTURE', 'pdlTransition')
call CheckGroup(2, '\', 'tclLineContinue')
call CheckGroup(3, 'DRSHIFT', 'pdlTransition')
call CheckGroup(4, 'DRUPDATE', 'pdlTransition')
call CheckGroup(5, 'DRSELECT', 'tclString')
call CheckGroup(6, '$states', 'tclVarRef')
call CheckGroup(7, 'DRSHIFT', 'pdlName')
call CheckGroup(7, 'IDLE', 'pdlName')
call CheckGroup(8, 'DRSELECT', 'tclString')
call CheckGroup(9, 'IDLE', '')
call CheckGroup(10, 'RESET', '')
call CheckGroup(12, 'RESET', '')
call CheckGroup(13, 'iApply', 'pdlCommand')
call CheckGroup(14, 'auto', 'pdlWriteMode')
call CheckGroup(16, 'auto', 'pdlWriteMode')
call CheckGroup(17, 'auto', 'pdlName')
call CheckGroup(18, 'on"', 'tclString')
call CheckGroup(19, 'automatic', '')
call setline(20, ['iWrite r 1 -icall', 'set x foo-after', 'iNote-status "hi"',
      \ 'get_icl_scope-period 2 ns', 'iApply -unknown; iReset -sync'])
for row in range(20, 24)
  call CheckGroup(row, '-', '')
endfor
call CheckGroup(24, '-sync', 'pdlOption')

" Switch spellings can be ordinary arguments to other PDL and Tcl commands.
call setline(25, ['iCall f -after IDLE:DRSELECT',
      \ 'iRead r -ignore_when_value_already_present auto',
      \ 'iWrite r 1 -after {DRSHIFT:DREXIT1 DREXIT1:DRUPDATE}',
      \ 'iForcePort p X -ignore_when_value_already_present auto',
      \ 'iComparePort [foo -after RESET:IDLE] Z -after IRUPDATE:IDLE',
      \ 'iWrite r [foo -ignore_when_value_already_present auto] \',
      \ '  -ignore_when_value_already_present auto; iCall f -after RESET:IDLE',
      \ 'set x [iForcePort p X -after DRSHIFT:DREXIT1] -after RESET:IDLE',
      \ 'set x [iWrite r 1 -ignore_when_value_already_present auto]',
      \ 'foo -ignore_when_value_already_present auto',
      \ '::iForcePort p -release -after {RESET:IDLE IDLE:DRSELECT}'])
call CheckGroup(25, 'IDLE', '')
call CheckGroup(26, 'auto', '')
call CheckGroup(27, 'DRSHIFT', '')
call CheckGroup(28, 'auto', '')
call CheckGroup(29, 'RESET', 'tclEmbeddedStatement')
call CheckGroup(29, 'Z', 'pdlPortValue')
call CheckGroup(29, 'IRUPDATE', 'pdlTransition')
call CheckGroup(30, 'auto', 'tclEmbeddedStatement')
call CheckGroup(31, 'auto', 'pdlWriteMode')
call CheckGroup(31, 'RESET', '')
call CheckGroup(32, 'DRSHIFT', 'pdlTransition')
call CheckGroup(32, 'RESET', '')
call CheckGroup(33, 'auto', 'pdlWriteMode')
call CheckGroup(34, 'auto', '')
call CheckGroup(35, 'DRSELECT', 'pdlTransition')
call setline(36, ['foo iWrite reg 1 -ignore_when_value_already_present auto',
      \ 'foo iComparePort pin 1 -after RESET:IDLE',
      \ 'iWrite reg 1 -ignore_when_value_already_present xiWrite',
      \ 'iForcePort pin X -after iForcePort.mock'])
call CheckGroup(36, 'auto', '')
call CheckGroup(37, 'RESET', '')
call assert_equal('', synIDattr(synID(38, strridx(getline(38), 'iWrite') + 1, 1), 'name'))
call CheckGroup(39, 'iForcePort.mock', '')
call setline(40, ['iWrite reg 1 -ignore_when_value_already_present auto',
      \ 'iCall f -ignore_when_value_already_present auto',
      \ 'iForcePort pin X -after RESET:IDLE', 'iCall f -after RESET:IDLE',
      \ 'iComparePort pin Z', 'iCall f -after RESET:IDLE'])
call CheckGroup(41, 'auto', '')
call CheckGroup(43, 'RESET', '')
call CheckGroup(45, 'RESET', '')
call setline(46, ['foo [iApply; iForcePort p Z -after RESET:IDLE] -after IDLE:DRSELECT',
      \ 'set x [iApply; iWrite r 1 -ignore_when_value_already_present auto] -ignore_when_value_already_present auto',
      \ 'foo [iApply', '  iComparePort p X -after RESET:IDLE] -after IDLE:DRSELECT',
      \ 'foo \', '  iForcePort p X -after RESET:IDLE',
      \ 'foo \', '  \', '  ::iWrite r 1 -ignore_when_value_already_present auto',
      \ 'iApply; \', '  iForcePort p X -after RESET:IDLE'])
for row in [46, 49]
  call CheckGroup(row, 'RESET', 'pdlTransition')
  call CheckGroup(row, 'DRSELECT', '')
endfor
call CheckGroup(47, 'auto]', 'pdlWriteMode')
call assert_equal('', synIDattr(synID(47, strridx(getline(47), 'auto') + 1, 1), 'name'))
call CheckGroup(51, 'RESET', '')
call CheckGroup(54, 'auto', '')
call CheckGroup(56, 'RESET', 'pdlTransition')
call setline(57, ['iForcePort p', 'foo -after RESET:IDLE',
      \ 'iComparePort pin[0]', 'iCall run -after RESET:IDLE'])
call CheckGroup(58, 'RESET', '')
call CheckGroup(60, 'RESET', '')

" A bare ] is data. Inside a substitution it ends the script before a suffix.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/closing-bracket.pdl')
let endings = [
      \ ['iApply', 'iApply', 'pdlCommand'],
      \ ['iGetReadData reg -hex', '-hex', 'pdlOption'],
      \ ['iNote -status', '-status', 'pdlOption'],
      \ ['iNote -comment', '-comment', 'pdlOption'],
      \ ['iPrefix -', '-', 'pdlPrefixReset'],
      \ ['iUseProcNameSpace -', '-', 'pdlPrefixReset'],
      \ ['iPDLLevel -level', '-level', 'pdlLevelOption'],
      \ ['iPDLLevel 1 -version STD_1687_2014', 'STD_1687_2014', 'pdlConstant'],
      \ ['iGoToTapState IDLE', 'IDLE', 'pdlConstant'],
      \ ['get_icl_scope', 'get_icl_scope', 'tclCommand'],
      \ ['get_icl_scope -iCall', '-iCall', 'pdlOption'],
      \ ['get_iclock_option -period', '-period', 'pdlShellOption'],
      \ ['display_message msg -warning', '-warning', 'pdlShellOption'],
      \ ['catch_output {iApply} -tee', '-tee', 'pdlShellOption'],
      \ ['iWrite reg 1 -ignore_when_value_already_present auto', 'auto', 'pdlWriteMode'],
      \ ['iForcePort pin X', 'X', 'pdlPortValue'],
      \ ['iComparePort pin Z -after RESET:IDLE', 'RESET', 'pdlTransition'],
      \ ['iForcePort pin 1 -after {DRSHIFT:DREXIT1 RESET:IDLE}', 'DRSHIFT', 'pdlTransition'],
      \ ['iClockOverride clk -period 10 ns', 'ns', 'pdlTimeUnit'],
      \ ['iRunLoop -time ${ticks}ms', 'ms', 'pdlTimeUnit'],
      \ ['iRunLoop -time 10ns', '10ns', 'pdlNumber'],
      \ ['iClockOverride clk -period 1.0e-3s', '1.0e-3s', 'pdlNumber'],
      \ ['iScan sc 8 -si {0xA B}', '{0x', 'pdlNumber']]
let row = 1
for [cmd, word, group] in endings
  call setline(row, [cmd . ']suffix; iReset', cmd . ']',
        \ 'set x [' . cmd . ']suffix', 'set x "[iReset; ' . cmd . ']suffix"'])
  for n in [row, row + 1]
    let column = stridx(getline(n), word) + 1
    call assert_notequal(group, synIDattr(synID(n, column, 1), 'name'), getline(n))
  endfor
  call CheckGroup(row, 'iReset', 'pdlCommand')
  call CheckGroup(row + 2, word, group)
  call CheckGroup(row + 3, word, group)
  let row += 4
endfor
call setline(row, ['iWrite reg 1 -ignore_when_value_already_present \', '  auto]tail',
      \ 'iForcePort pin X -after \', '  {RESET:IDLE', '   IDLE:DRSELECT}]tail',
      \ 'set x [iForcePort pin Z -after \', '  {RESET:IDLE IDLE:DRSELECT}]tail'])
call CheckGroup(row + 1, 'auto', '')
call CheckGroup(row + 3, 'RESET', '')
call CheckGroup(row + 4, 'DRSELECT', '')
call CheckGroup(row + 6, 'DRSELECT', 'pdlTransition')
call setline(row + 7, ['iPDLLevel -level {iWrite} -version STD_1687_2014',
      \ 'iPDLLevel -level 0x$n', 'set x [# open', ' iGetReadData r -hex]suffix'])
call CheckGroup(row + 7, 'iWrite', 'pdlMessage')
call CheckGroup(row + 8, '0x', 'pdlNumber')
call CheckGroup(row + 10, '-hex', 'pdlOption')
call setline(row + 11, ['set x [if {0} {iNote name]tail}; iGetReadData reg -hex]suffix',
      \ 'set x "[if {0} {set tmp name]tail}; iGetReadData reg -bin]suffix"',
      \ 'iCall run [if {1} {if {0} {iNote name]tail}}; iGetReadData reg -dec] iWrite'])
call CheckGroup(row + 11, '-hex', 'pdlOption')
call CheckGroup(row + 12, '-bin', 'pdlOption')
call CheckGroup(row + 12, 'suffix', 'tclString')
call CheckGroup(row + 13, '-dec', 'pdlOption')
call CheckGroup(row + 13, 'iWrite', 'pdlName')
call setline(row + 14, ['set match [expr {"prpg" in $required ? 1 : 0}]',
      \ 'iGetReadData reg -hex]tail; iReset'])
call CheckGroup(row + 14, 'prpg', 'tclString')
call CheckGroup(row + 15, '-hex', '')
call CheckGroup(row + 15, 'iReset', 'pdlCommand')

" IEEE 7.7–7.8. A literal closing bracket belongs to the same Tcl word.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/radix-words.pdl')
let row = 1
for cmd in ['iWrite r', 'iWrite r[7:0]', 'iRead r', 'iCall f', 'iState r',
      \ 'iForcePort pin', 'iComparePort pin', 'iScan sc 8 -si', 'iScan sc 8 -so',
      \ 'iRunLoop', 'iRunLoop -tck', 'iClockOverride clk -freqDivider',
      \ 'set x', 'append x', 'dict set d k', 'list']
  for value in ['0xAF', '0XxF', '0b10X', '0B01z', '42']
    let arg = cmd . ' ' . value
    call setline(row, [arg . ']tail; iApply', arg . ']', arg . '; iApply',
          \ 'set x [iReset; ' . arg . ']tail', 'iCall f [' . arg . '] iWrite'])
    call CheckGroup(row, value, '')
    call CheckGroup(row, 'iApply', 'pdlCommand')
    call CheckGroup(row + 1, value, '')
    for n in range(row + 2, row + 4)
      call CheckGroup(n, value, value ==# '42' ? 'tclNumber' : 'pdlNumber')
    endfor
    call CheckGroup(row + 4, '] iWrite', 'tclEmbeddedStatement')
    let row += 5
  endfor
endfor
call setline(row, ['iRead r[0xF:0b1] iWrite', 'iRead r(0b1:0xA) iWrite',
      \ 'iRead r\[0xA:0b1\] iWrite', 'iCall f [iRead r[0xF] 0xA] iWrite',
      \ 'iScan s 4 -si \', '  0xA]tail; iReset', 'set x [iScan s 4 -si \', '  0xA]tail',
      \ 'set n [expr {0xF+0b1}]', 'iWrite reg 0x[format %X $n]'])
for n in range(row, row + 3)
  call CheckGroup(n, '0x', 'pdlNumber')
  call CheckGroup(n, 'iWrite', 'pdlName')
endfor
call CheckGroup(row, '0b1', 'pdlNumber')
call CheckGroup(row + 3, '0xA', 'pdlNumber')
call CheckGroup(row + 5, '0xA', '')
call CheckGroup(row + 5, 'iReset', 'pdlCommand')
call CheckGroup(row + 7, '0xA', 'pdlNumber')
call CheckGroup(row + 8, '0xF', 'pdlNumber')
call CheckGroup(row + 8, '0b1', 'pdlNumber')
call CheckGroup(row + 9, 'format', 'tclCommand')
call setline(row + 10, ['set x [list 123]tail', 'iCall f [list 0] iWrite'])
call CheckGroup(row + 10, '123', 'tclNumber')
call CheckGroup(row + 11, '0', 'tclNumber')
let row += 12
for cmd in ['string cat', 'format %s', 'display_message', 'get_icl_instances -name']
  call setline(row, [cmd . ' 0xAF]tail; iApply', 'set x [' . cmd . ' 0xAF]tail',
        \ cmd . ' 42]tail; iApply', 'set x [' . cmd . ' 42]tail'])
  call CheckGroup(row, '0xAF', '')
  call CheckGroup(row + 1, '0xAF', 'tclNumber')
  call CheckGroup(row + 2, '42', '')
  call CheckGroup(row + 3, '42', 'tclNumber')
  let row += 4
endfor

" Level 1 iCall arguments can include literal brackets and signed words.
for [value, group] in [['42', 'tclNumber'], ['0xAF', 'pdlNumber'], ['0b10', 'pdlNumber']]
  for sign in ['', '+', '-']
    let arg = 'iCall f ' . sign . value
    call setline(row, [arg . ']tail iWrite; iApply', arg . '] iWrite',
          \ arg . ' iWrite', 'iCall run [' . arg . ']tail iWrite',
          \ 'iCall f \', sign . value . ']tail iWrite'])
    for n in [row, row + 1, row + 5]
      call CheckGroup(n, value, '')
      call CheckGroup(n, 'iWrite', 'pdlName')
    endfor
    call CheckGroup(row, 'iApply', 'pdlCommand')
    for n in [row + 2, row + 3]
      call CheckGroup(n, value, group)
      call CheckGroup(n, 'iWrite', 'pdlName')
    endfor
    let row += 6
  endfor
endfor
for cmd in ['format %s', 'display_message', 'string cat', 'get_icl_instances -name']
  call setline(row, [cmd . ' -42]tail iWrite', 'set x [' . cmd . ' -42]tail',
        \ cmd . ' +0xAF]tail iWrite', 'set x [' . cmd . ' +0xAF]tail'])
  call CheckGroup(row, '42', '')
  call CheckGroup(row + 1, '42', 'tclNumber')
  call CheckGroup(row + 2, '0xAF', '')
  call CheckGroup(row + 3, '0xAF', 'tclNumber')
  call CheckGroup(row, 'iWrite', '')
  call CheckGroup(row + 2, 'iWrite', '')
  let row += 4
endfor
call setline(row, ['set x [expr 10-42]', 'set x [expr 10+0xAF]', 'iCall f 42]tail; iWrite r 1'])
call CheckGroup(row, '42', 'tclNumber')
call CheckGroup(row + 1, '0xAF', 'pdlNumber')
call CheckGroup(row + 2, 'iWrite', 'pdlCommand')
let row += 3
for suffix in [']tail', 'long-tail', 'a/b', 'a\ b', 'a\;b', 'a{b}c', '{}', '{{}}',
      \ 'a}b', 'a\}b', 'a{b', '[format %s v]-more', '$name-more']
  call setline(row, 'iCall f -42]' . suffix . ' iWrite; iApply')
  call CheckGroup(row, '42', '')
  call CheckGroup(row, 'iWrite', 'pdlName')
  call CheckGroup(row, 'iApply', 'pdlCommand')
  let row += 1
endfor
call CheckGroup(row - 2, 'format', 'tclCommand')
call CheckGroup(row - 1, 'name', 'tclVarRef')
call setline(row, ['set x [list 0x1/2]tail', 'set x [list 0x1+0x2]tail',
      \ 'iScan sc 0x1+0x2; iApply'])
call CheckGroup(row, '2', 'tclNumber')
call CheckGroup(row + 1, '0x2', 'pdlNumber')
call CheckGroup(row + 2, '0x2', 'tclNumber')
call setline(row + 3, ['if {1} {iCall f -42]a{b}} else {iWrite r 1}; iApply',
      \ 'iCall f +0xFF]{$name} iWrite; iApply'])
call CheckGroup(row + 3, 'iWrite', 'pdlCommand')
call CheckGroup(row + 3, 'iApply', 'pdlCommand')
call CheckGroup(row + 4, 'name', 'tclVarRef')
call CheckGroup(row + 4, 'iWrite', 'pdlName')

" Cycle counts and frequency factors can assemble digits in level-1 PDL.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/clock-counts.pdl')
call setline(1, ['iRunLoop 0b$cycles -tck', 'iRunLoop -tck 0x[format %X $n]; iApply',
      \ 'iClockOverride clk -freqMultiplier 0B${mult} -freqDivider \',
      \ '  0X[format %X [expr {$n + 1}]]',
      \ 'iRunLoop 0x1A -sck iWrite', 'iRunLoop -time 0x$n', 'iRunLoop', '0x$n',
      \ 'iNote {iRunLoop 0x$n}', 'iRunLoop 0x$'])
call CheckGroup(1, '0b', 'pdlNumber')
call CheckGroup(1, '$cycles', 'tclVarRef')
call CheckGroup(2, '0x', 'pdlNumber')
call CheckGroup(2, 'format', 'tclCommand')
call CheckGroup(2, 'iApply', 'pdlCommand')
call CheckGroup(3, '0B', 'pdlNumber')
call CheckGroup(3, '${mult}', 'tclVarRef')
call CheckGroup(4, '0X', 'pdlNumber')
call CheckGroup(4, 'expr', 'tclCommand')
call CheckGroup(5, '0x1A', 'pdlNumber')
call CheckGroup(5, 'iWrite', 'pdlName')
call CheckGroup(6, '0x', '')
call CheckGroup(8, '0x', '')
call CheckGroup(9, '0x', 'pdlMessage')
call CheckGroup(10, '0x', '')
call setline(11, ['string cat -tck 0x$n', 'concat -freqMultiplier 0x$n',
      \ 'foo -freqDivider 0x$n', 'iClockOverride clk; foo -freqDivider 0x$n',
      \ 'iClockOverride clk -source [list iWrite] -freqDivider 0b$div',
      \ 'foo -freqMultiplier 0x$n', 'iRunLoop -tck \', '  0x$count; iApply'])
for i in [11, 12, 13, 14, 16]
  call CheckGroup(i, '0x', '')
endfor
call CheckGroup(15, 'iWrite', 'pdlName')
call CheckGroup(15, '0b', 'pdlNumber')
call CheckGroup(18, '0x', 'pdlNumber')
call CheckGroup(18, 'iApply', 'pdlCommand')
call setline(19, ['iClockOverride clk -period 2.5 ns', 'foo -freqDivider 0x$n',
      \ 'iClockOverride clk -period 2.5', 'foo -freqMultiplier 0x$n'])
call CheckGroup(20, '0x', '')
call CheckGroup(22, '0x', '')

" Attached units, a separate unit and a Tcl variable are distinct tokens.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/clock-override.pdl')
let units = split('s ms us ns ps fs as')
call setline(1, map(copy(units), '"iClockOverride clk -period 2.5e-3 " . v:val . "; iApply"'))
for i in range(len(units))
  call CheckGroup(i + 1, '2.5e-3', 'tclNumber')
  call CheckGroup(i + 1, units[i] . ';', 'pdlTimeUnit')
endfor
call setline(8, ['iClockOverride clk -period 10ns', 'iClockOverride clk -period \',
      \ '  $ticks \', '  ns', 'iClockOverride clk -period 10', 'ms',
      \ 'iClockOverride clk -period 2 ns_bad', 'iWrite clk ns',
      \ 'iNote "iClockOverride clk -period 10 ns"',
      \ 'iClockOverride clk -period [expr {2 * $half}] ns',
      \ 'iClockOverride clk -period [expr {[iGetReadData r -dec] + 1}] \',
      \ '  ps; iApply', 'iClockOverride clk -period "10 ns"',
      \ 'iClockOverride clk -period "$ticks" ns', 'iClockOverride clk -period {10} ns',
      \ 'iClockOverride clk -period \', '  "10" ms', 'iApply'])
call CheckGroup(8, '10ns', 'pdlNumber')
call CheckGroup(10, '$ticks', 'tclVarRef')
call CheckGroup(11, 'ns', 'pdlTimeUnit')
call CheckGroup(13, 'ms', '')
call CheckGroup(14, 'ns_bad', '')
call CheckGroup(15, 'ns', 'pdlName')
call CheckGroup(16, 'ns', 'tclString')
call CheckGroup(17, 'expr', 'tclCommand')
call CheckGroup(17, '$half', 'tclVarRef')
call CheckGroup(17, 'ns', 'pdlTimeUnit')
call CheckGroup(18, 'iGetReadData', 'pdlCommand')
call CheckGroup(18, '-dec', 'pdlOption')
call CheckGroup(19, 'ps', 'pdlTimeUnit')
call CheckGroup(19, 'iApply', 'pdlCommand')
call CheckGroup(20, 'ns', 'tclString')
call CheckGroup(21, '$ticks', 'tclVarRef')
call CheckGroup(21, 'ns', 'pdlTimeUnit')
call CheckGroup(22, 'ns', 'pdlTimeUnit')
call CheckGroup(24, '10', 'tclString')
call CheckGroup(24, 'ms', 'pdlTimeUnit')
call CheckGroup(25, 'iApply', 'pdlCommand')

" One period word can mix numeric text and Tcl substitutions.
call setline(26, ['iClockOverride clk -period ${whole}.${part} ns; iApply',
      \ 'iClockOverride clk -period 0.$part ns',
      \ 'iClockOverride clk -period [expr 1].0 ns',
      \ 'iClockOverride clk -period $ticks([list [list [list key]]]) ns',
      \ 'set t [iClockOverride clk -period $n.[expr {',
      \ '  2 * $half}] \', '  ps]; iApply',
      \ 'iClockOverride clk -period $n.5', 'ns',
      \ 'iClockOverride clk -period 10ms ns', 'iClockOverride clk -period bogus ns',
      \ 'iClockOverride clk -period [expr 1]ms ns', 'iClockOverride clk -period $n.5ms ns',
      \ 'iClockOverride clk -period [expr 1]0.5e-3ms ns; iApply',
      \ 'iClockOverride clk -period $ticks([list [list [list key]]],0) ns',
      \ 'iClockOverride clk -period $ticks([list [list [list key]]] ns ) ps; iApply',
      \ 'iClockOverride clk -period $ticks([list [list [list key]]] ns', 'iApply',
      \ 'iClockOverride clk -period $ticks([list key] \', '  ns ) ps'])
for i in range(26, 29)
  call CheckGroup(i, 'ns', 'pdlTimeUnit')
endfor
call CheckGroup(26, '${part}', 'tclVarRef')
call CheckGroup(26, 'iApply', 'pdlCommand')
call CheckGroup(28, '.0', 'tclNumber')
call CheckGroup(29, 'list', 'tclCommand')
call CheckGroup(31, '$half', 'tclVarRef')
call CheckGroup(32, 'ps', 'pdlTimeUnit')
call CheckGroup(32, 'iApply', 'pdlCommand')
call CheckGroup(35, '10ms', 'pdlNumber')
call CheckGroup(38, '5ms', 'pdlNumber')
call CheckGroup(39, '0.5e-3ms', 'pdlNumber')
call CheckGroup(39, 'ms', 'pdlNumber')
call CheckGroup(39, 'iApply', 'pdlCommand')
for i in range(34, 39)
  call CheckGroup(i, 'ns', '')
endfor
call CheckGroup(40, 'ns', 'pdlTimeUnit')
call CheckGroup(41, 'ns', '')
call CheckGroup(41, 'ps', 'pdlTimeUnit')
call CheckGroup(41, 'iApply', 'pdlCommand')
call CheckGroup(42, 'ns', '')
call CheckGroup(43, 'iApply', 'pdlCommand')
call CheckGroup(45, 'ns', '')
call CheckGroup(45, 'ps', 'pdlTimeUnit')

" Only an override takes a separate period unit. A computed time can
" attach its suffix directly to the end of a Tcl substitution.
call setline(1, ['string cat -period 10 ns', 'foo -period $n ps',
      \ 'iClockOverride clk -period 2 fs; concat -period 1 ns',
      \ 'iClockOverride clk -period ${n}ms; iApply',
      \ 'iClockOverride clk -period [expr {$n + 1}]ns ps',
      \ 'iRunLoop -time ${n}us; iApply',
      \ 'iRunLoop -time [expr {$n + 1}]as',
      \ 'iRunLoop -time $ticks(idx)ns',
      \ 'iRunLoop -time $ticksns', 'iRunLoop -time $ticks ns',
      \ 'iRunLoop -time [expr 1]0.5e-3ms', 'iRunLoop -time [expr 1]ms_more',
      \ 'set t [::iRunLoop -time \', '  [expr 2]ps]; iReset',
      \ 'iClockOverride clk -source [string cat -period 1 ns] -period 3 ms',
      \ 'iNote {iRunLoop -time ${n}ns}',
      \ 'iRunLoop -time "10ns"; iApply', 'iRunLoop -time "${n}us"; iReset'])
syntax sync fromstart
call CheckGroup(1, 'ns', '')
call CheckGroup(2, 'ps', '')
call CheckGroup(3, 'fs', 'pdlTimeUnit')
call CheckGroup(3, 'ns', '')
call CheckGroup(4, 'ms', 'pdlTimeUnit')
call CheckGroup(4, 'iApply', 'pdlCommand')
call CheckGroup(5, 'ns', 'pdlTimeUnit')
call CheckGroup(5, 'ps', '')
call CheckGroup(6, 'us', 'pdlTimeUnit')
call CheckGroup(6, 'iApply', 'pdlCommand')
call CheckGroup(7, 'as', 'pdlTimeUnit')
call CheckGroup(8, 'ns', 'pdlTimeUnit')
call CheckGroup(9, 'ns', 'tclVarRef')
call CheckGroup(10, 'ns', '')
call CheckGroup(11, '0.5e-3ms', 'pdlNumber')
call CheckGroup(12, 'ms_more', '')
call CheckGroup(14, 'ps', 'pdlTimeUnit')
call CheckGroup(14, 'iReset', 'pdlCommand')
call CheckGroup(15, 'ns', 'tclEmbeddedStatement')
call CheckGroup(15, 'ms', 'pdlTimeUnit')
call CheckGroup(16, 'ns', 'pdlMessage')
call CheckGroup(17, '10ns', 'tclString')
call CheckGroup(17, 'iApply', 'pdlCommand')
call CheckGroup(18, 'us', 'tclString')
call CheckGroup(18, 'iReset', 'pdlCommand')
call setline(19, ['concat iClockOverride clk -period 2 ns',
      \ 'string cat iRunLoop -time ${n}ms',
      \ 'set cmd [concat iClockOverride clk -period 3 ns]; iApply',
      \ 'string cat iApply [iRunLoop -time ${n}ms]; iReset',
      \ 'string cat ] iRunLoop -time ${n}ms', 'concat ] iClockOverride clk -period 4 ns'])
call CheckGroup(19, 'iClockOverride', '')
call CheckGroup(19, 'ns', '')
call CheckGroup(20, 'iRunLoop', '')
call CheckGroup(20, 'ms', '')
call CheckGroup(21, 'ns', '')
call CheckGroup(21, 'iApply', 'pdlCommand')
call CheckGroup(22, 'iApply', '')
call CheckGroup(22, 'iRunLoop', 'pdlCommand')
call CheckGroup(22, 'ms', 'pdlTimeUnit')
call CheckGroup(22, 'iReset', 'pdlCommand')
call CheckGroup(23, 'ms', '')
call CheckGroup(24, 'ns', '')
call setline(25, ['string cat {*}{; iRunLoop -time ${n}ms}; iApply',
      \ 'concat {*}{[iRunLoop -time ${n}ms]}; iApply',
      \ 'join {iRunLoop -time ${n}ms}; iApply',
      \ 'concat {*}"iRead [iRunLoop -time ${n}ms]"; iApply'])
for row in range(25, 27)
  call CheckGroup(row, 'iRunLoop', '')
  call CheckGroup(row, 'ms', '')
  call CheckGroup(row, 'iApply', 'pdlCommand')
endfor
call CheckGroup(28, 'iRead', 'tclString')
call CheckGroup(28, 'ms', 'pdlTimeUnit')
call CheckGroup(28, 'iApply', 'pdlCommand')

" Check every IEEE command and switch in a command stream, including Tcl calls.
let stream = readfile(cases . 'standard/pdl/commands.pdl')
      \ + ['iRunLoop 10 -tck', 'set d [iGetReadData iface -chain data -dec]']
call setline(1, stream)
let seen = {'pdlCommand': {}, 'pdlOption': {}}
for i in range(len(stream))
  if stream[i] =~# '^\s*#'
    continue
  endif
  for word in split(stream[i], '[^a-zA-Z0-9_-]\+')
    if word =~# '^\%(i[A-Z]\|-\a\)'
      let group = word[0] ==# '-' ? 'pdlOption' : 'pdlCommand'
      call CheckGroup(i + 1, word, group)
      let seen[group][word] = 1
    endif
  endfor
endfor
call assert_equal(24, len(seen.pdlCommand))
call assert_equal(30, len(seen.pdlOption))

" IEEE 7.9.13 and 8.2. Bracketed scripts need the same switch values.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/booleans.pdl')
call setline(1, ['iNote "[iOverrideScanInterface on -capture off -update on -broadcast \',
      \ '  off] iRead"', 'iCall run [iWrite off on -ignore_when_value_already_present off] on',
      \ 'iCall run [iWrite r 1 -ignore_when_value_already_present \', '  on] iRead',
      \ 'iOverrideScanInterface off -capture "on"', 'iWrite r on'])
call CheckGroup(1, 'on -capture', 'pdlName')
call CheckGroup(1, 'off -update', 'tclBoolean')
call CheckGroup(1, 'on -broadcast', 'tclBoolean')
call CheckGroup(2, 'off]', 'tclBoolean')
call CheckGroup(2, 'iRead', 'tclString')
call CheckGroup(3, 'off on', 'pdlName')
call CheckGroup(3, 'on -ignore', 'pdlName')
call CheckGroup(3, 'off]', 'tclBoolean')
call CheckGroup(5, 'on]', 'tclBoolean')
call CheckGroup(5, 'iRead', 'pdlName')
call CheckGroup(6, 'on"', 'tclString')
call CheckGroup(7, 'on', 'pdlName')

" IEEE 7.9.6–7.9.7. Only the first argument can reset a prefix or namespace.
for cmd in ['iPrefix', 'iUseProcNameSpace']
  execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/' . cmd . '.pdl')
  call setline(1, [cmd . ' -', cmd . ' -; iApply', cmd . ' \', '  \', '-',
        \ 'iProc p {} {' . cmd . ' -}', 'set x "[' . cmd . ' -]"',
        \ cmd . ' IDLE', cmd . ' iWrite', cmd . ' $name', cmd . ' -extra',
        \ cmd . ' name -', cmd, '-', 'iCall ' . cmd . ' -', 'iGoToTapState -',
        \ 'expr {2 - 1}', 'iNote "' . cmd . ' -"'])
  for row in [1, 2, 5, 6, 7]
    call CheckGroup(row, '-', 'pdlPrefixReset')
  endfor
  call CheckGroup(2, 'iApply', 'pdlCommand')
  call CheckGroup(3, '\', 'tclLineContinue')
  call CheckGroup(8, 'IDLE', 'pdlName')
  call CheckGroup(9, 'iWrite', 'pdlName')
  call CheckGroup(10, '$name', 'tclVarRef')
  for row in [11, 12, 14, 15, 16, 17]
    call CheckGroup(row, '-', '')
  endfor
  call CheckGroup(18, '-', 'tclString')
endfor

" Tessent Shell uses PDL command spellings as scope options.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/scope.pdl')
call setline(1, ['set path [get_icl_scope -iCall]', 'puts "[get_icl_scope -icall]"',
      \ 'iCall f [get_icl_scope -iCall] iRead', 'get_icl_scope \', '  -iCall',
      \ 'iWrite get_icl_scope iCall', 'iNote "[get_icl_scope] -iCall"',
      \ 'get_icl_scope -icall_more', 'get_icl_scope', '-icall', 'iCall target'])
for row in [1, 2, 3, 4]
  call CheckGroup(row, 'get_icl_scope', 'tclCommand')
endfor
call CheckGroup(1, 'iCall', 'pdlOption')
call CheckGroup(2, '-icall', 'pdlOption')
call CheckGroup(3, '-iCall', 'pdlOption')
call CheckGroup(3, 'iRead', 'pdlName')
call CheckGroup(5, '-iCall', 'pdlOption')
call CheckGroup(6, 'get_icl_scope', 'pdlName')
call CheckGroup(6, 'iCall', 'pdlName')
call CheckGroup(7, '-iCall', 'tclString')
call CheckGroup(8, '-icall', '')
call CheckGroup(10, '-icall', '')
call CheckGroup(11, 'iCall', 'pdlCommand')
call CheckGroup(11, 'target', 'pdlProcedure')
call setline(12, ['get_icl_scope -iPrefix', 'get_icl_scope \', '  -iPrefix',
      \ 'iNote "prefix [get_icl_scope -iPrefix]"', 'iPrefix -; iCall iPrefix;',
      \ 'iCall [get_icl_scope -iPrefix].iRead iApply; iReset',
      \ 'get_icl_scope -iPrefix-extra', 'puts -iPrefix', 'iNote "-iPrefix"'])
for row in [12, 14, 15, 17]
  call CheckGroup(row, '-iPrefix', 'pdlOption')
  call CheckGroup(row, 'iPrefix', 'pdlOption')
endfor
call CheckGroup(16, 'iPrefix', 'pdlCommand')
call CheckGroup(16, '-', 'pdlPrefixReset')
call CheckGroup(16, 'iPrefix;', 'pdlProcedure')
call CheckGroup(17, 'iRead', 'pdlProcedure')
call CheckGroup(17, 'iApply', 'pdlName')
call CheckGroup(17, 'iReset', 'pdlCommand')
call CheckGroup(18, '-iPrefix', '')
call CheckGroup(19, '-iPrefix', '')
call CheckGroup(20, '-iPrefix', 'tclString')
call setline(21, ['dict set flags get_icl_scope -iPrefix', 'lappend args get_icl_scope -iCall',
      \ 'proc get_icl_scope {} {iRead r}', 'get_icl_scope-extra -iPrefix',
      \ 'set x [dict get $data get_icl_scope -iCall]', 'iNote "[  get_icl_scope -iPrefix]"'])
for row in range(21, 25)
  call CheckGroup(row, 'get_icl_scope', '')
endfor
call CheckGroup(21, '-iPrefix', '')
call CheckGroup(21, 'iPrefix', '')
call CheckGroup(22, '-iCall', '')
call CheckGroup(22, 'iCall', '')
call CheckGroup(25, '-iCall', '')
call CheckGroup(25, 'iCall', '')
call CheckGroup(26, 'get_icl_scope', 'tclCommand')
call CheckGroup(26, '-iPrefix', 'pdlOption')
call setline(27, ['set s [::get_icl_scope -iPrefix]',
      \ 'iCall [::get_icl_scope -iCall].iRead iApply',
      \ 'iWrite [::get_icl_scope -iPrefix].iApply iRead'])
call CheckGroup(27, 'get_icl_scope', 'tclCommand')
call CheckGroup(27, '-iPrefix', 'pdlOption')
call CheckGroup(28, 'iRead', 'pdlProcedure')
call CheckGroup(28, 'iApply', 'pdlName')
call CheckGroup(29, 'iApply', 'pdlName')
call CheckGroup(29, 'iRead', 'pdlName')

" Tcl switches in generated Tessent PDL belong to their own commands.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/tcl-switches.pdl')
call setline(1, ['return -code error', 'switch -nocase $mode {}',
      \ 'if {[regexp -nocase {abc} $s]} {iApply}',
      \ 'set a [string match -nocase $pattern $s]',
      \ 'set b [string map -nocase $map $s]',
      \ 'iNote "[string equal -nocase $s abc]"',
      \ 'set c [string is boolean -strict $flag]',
      \ 'set d [string is integer -strict $n]',
      \ 'iCall regexp -nocase', 'iNote "return -code error"',
      \ 'return -codeextra', 'string length -nocase', 'puts -strict',
      \ 'regexp -code foo', 'string match -strict foo', 'return -nocase'])
call CheckGroup(1, '-code', 'tcltkSwitch')
for n in range(2, 6)
  call CheckGroup(n, '-nocase', 'tcltkSwitch')
endfor
call CheckGroup(3, 'iApply', 'pdlCommand')
call CheckGroup(7, '-strict', 'tcltkSwitch')
call CheckGroup(8, '-strict', 'tcltkSwitch')
call CheckGroup(10, '-code', 'tclString')
for n in [9, 11, 12, 13, 14, 15, 16]
  call CheckGroup(n, '-', '')
endfor

" IEEE 8.2. A literal word can contain script punctuation and PDL names.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/tcl-data.pdl')
for header in ['append msg', 'lappend args', 'puts -nonewline stdout',
      \ 'return', 'return -code error', 'lsort', 'array names vars', 'binary format a*']
  let row = line('$')
  call setline(row, [header . ' {iRead; # iWrite}; iApply',
        \ '::' . header . ' \', '  {iScan {nested} " ]}; iReset', 'iRead r 0', ''])
  call CheckGroup(row, 'iRead', 'pdlMessage')
  call CheckGroup(row, 'iWrite', 'pdlMessage')
  call CheckGroup(row, 'iApply', 'pdlCommand')
  call CheckGroup(row + 1, '\', 'tclLineContinue')
  call CheckGroup(row + 2, 'iScan', 'pdlMessage')
  call CheckGroup(row + 2, 'iReset', 'pdlCommand')
  call CheckGroup(row + 3, 'iRead', 'pdlCommand')
endfor
let row = line('$')
call setline(row, ['append iWrite 0b01 0xFF; iApply', 'lappend words iRead -si; iReset',
      \ 'incr iApply; iRead r', 'array names iScan; iReset',
      \ 'binary scan $data B* iWrite; iApply', 'return -code error iScan; iReset',
      \ 'iCall f [lappend xs {iRead ]} [iGetReadData r -hex]] iWrite; iApply',
      \ 'puts stderr "iRead [iGetStatus] $msg"; iApply',
      \ 'iProc append {iWrite} {iApply}', 'proc return {} {iRead r; iReset}',
      \ 'append msg data\;#tail; # iWrite', 'iReset'])
for [offset, word] in [[0, 'iWrite'], [1, 'iRead'], [1, '-si'], [2, 'iApply'],
      \ [3, 'iScan'], [4, 'iWrite'], [5, 'iScan']]
  call CheckGroup(row + offset, word, '')
endfor
call CheckGroup(row, '0b01', 'pdlNumber')
call CheckGroup(row, '0xFF', 'pdlNumber')
call CheckGroup(row + 4, 'scan', 'tclCommand')
call CheckGroup(row + 5, '-code', 'tcltkSwitch')
call CheckGroup(row + 6, 'iRead', 'pdlMessage')
call CheckGroup(row + 6, 'iGetReadData', 'pdlCommand')
call CheckGroup(row + 6, '-hex', 'pdlOption')
call CheckGroup(row + 6, 'iWrite', 'pdlName')
call CheckGroup(row + 6, 'iApply', 'pdlCommand')
call CheckGroup(row + 7, 'iRead', 'tclString')
call CheckGroup(row + 7, 'iGetStatus', 'pdlCommand')
call CheckGroup(row + 7, '$msg', 'tclVarRef')
call CheckGroup(row + 8, 'append', 'pdlProcedure')
call CheckGroup(row + 8, 'iWrite', 'pdlName')
call CheckGroup(row + 8, 'iApply', 'pdlCommand')
call CheckGroup(row + 9, 'iRead', 'pdlCommand')
call CheckGroup(row + 10, '#tail', '')
call CheckGroup(row + 10, 'iWrite', 'tclComment')
call CheckGroup(row + 11, 'iReset', 'pdlCommand')
call append('$', ['lappend names {*}{iRead; # iWrite}; iApply',
      \ 'append msg {*}"iRead [iGetStatus]"; iReset',
      \ 'iCall f [lappend names \', '{*}{iRead ]}] iWrite; iApply'])
call CheckGroup(row + 12, 'iRead', 'pdlMessage')
call CheckGroup(row + 12, 'iApply', 'pdlCommand')
call CheckGroup(row + 13, 'iRead', 'tclString')
call CheckGroup(row + 13, 'iGetStatus', 'pdlCommand')
call CheckGroup(row + 13, 'iReset', 'pdlCommand')
call CheckGroup(row + 15, 'iRead', 'pdlMessage')
call CheckGroup(row + 15, 'iWrite', 'pdlName')
call CheckGroup(row + 15, 'iApply', 'pdlCommand')

" Tcl subcommands may be computed. A bare ] closes only a substitution.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/tcl-data-boundaries.pdl')
call setline(1, ['array {set} vars {iRead; # x 1}; iApply',
      \ 'binary $op a* {iRead; # x}; iApply',
      \ 'array [list names] d {iRead; # text}; iApply',
      \ 'binary "format" a* {iRead; # text}; iApply',
      \ 'append m ] {iRead; # hi}; iApply',
      \ 'lappend m [iGetStatus] word] {iRead " in braced text}; iApply',
      \ 'iReset', 'iCall f [append m data] iWrite; iApply',
      \ 'iCall f [', '  append m data] iWrite; iApply',
      \ 'set x "[append m text]"; iReset',
      \ 'iProc p {} {append msg a}; iReset',
      \ 'array set ] {iRead; # 0 1}; iApply',
      \ 'binary format a*a* ] {iRead; # hi}; iApply',
      \ 'return -errorinfo ] {iRead; # x}; iApply',
      \ 'iCall f [array names d] iWrite; iApply',
      \ 'iCall f [binary $op a* $v] iWrite; iApply',
      \ 'iCall f [return -code error text] iWrite; iApply',
      \ 'iCall f [iApply; append m data] iWrite; iReset'])
for n in range(1, 6) + [13, 14, 15]
  call CheckGroup(n, 'iRead', 'pdlMessage')
  call CheckGroup(n, 'iApply', 'pdlCommand')
endfor
call CheckGroup(2, '$op', 'tclVarRef')
call CheckGroup(6, 'iGetStatus', 'pdlCommand')
for n in [7, 11, 12, 19]
  call CheckGroup(n, 'iReset', 'pdlCommand')
endfor
for n in [8, 10, 16, 17, 18, 19]
  call CheckGroup(n, 'iWrite', 'pdlName')
  call CheckGroup(n, 'iApply', 'pdlCommand')
endfor

" Level-1 Tcl patterns and variable names are data. A literal semicolon
" followed by a hash must not hide a later script or command.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/patterns.pdl')
call setline(1, ['if {[regexp {^iWrite; # iRead} $s]} {iReset}',
      \ 'regexp -nocase {iRead|iWrite} [iGetStatus]; iReset',
      \ 'regsub -all {iRead} $s {iApply; # iCall}; iReset',
      \ 'if {[string match -nocase {iWrite; # iRead} $s]} {iReset}',
      \ 'string equal {iWrite; # iRead} $s; iReset',
      \ 'string map {iRead iApply} [iGetStatus]; iReset',
      \ 'if {[info exists regs(iRead)]} {iReset}',
      \ 'if {[info exists regs([iGetStatus])]} {iReset}',
      \ 'if {[iGetStatus] in {iRead iWrite}} {iReset}',
      \ 'if {$s ni {iRead iWrite}} {iReset}',
      \ 'regexp -all -nocase -- {iRead} [iGetStatus]; iReset',
      \ 'regexp {^[a-zA-Z]{4,6}$} [iGetStatus]; iReset',
      \ 'regexp {iRead\}; # iWrite} $s; iReset',
      \ 'regexp {$iRead [iWrite]} "$s [iGetStatus]"; iReset',
      \ 'if {[regexp \', '  {iRead; # iWrite} $s]} {iReset}',
      \ 'regexp {^iRead$} $s; # iWrite', 'iReset'])
for row in range(1, 14) + [16, 18]
  call CheckGroup(row, 'iReset', 'pdlCommand')
  if stridx(getline(row), 'iRead') >= 0
    call CheckGroup(row, 'iRead', '')
  endif
  if stridx(getline(row), 'iGetStatus') >= 0
    call CheckGroup(row, 'iGetStatus', 'pdlCommand')
  endif
endfor
call CheckGroup(3, 'iApply', '')
call CheckGroup(3, 'iCall', '')
call CheckGroup(7, 'info', 'tclCommand')
call CheckGroup(11, '-nocase', 'tcltkSwitch')
call CheckGroup(13, 'iWrite', '')
call CheckGroup(14, 'iWrite', '')
call CheckGroup(14, '$s', 'tclVarRef')
call CheckGroup(17, 'iWrite', 'tclComment')

call setline(19, ['if {$PARAM(enable) in {0 0b0}} {iApply}',
      \ 'if {$mode ni {off external}} {iWrite ctrl 1}',
      \ 'if {$mode in {{iRead iWrite} {iReset; # iScan}}} {iApply}',
      \ 'foreach k in {iApply}', 'iCall in iRead; iReset'])
call CheckGroup(19, '0 ', 'tclNumber')
call CheckGroup(19, '0b0', 'pdlNumber')
call CheckGroup(20, 'off', 'tclBoolean')
call CheckGroup(21, 'iScan', '')
call CheckGroup(21, 'iApply', 'pdlCommand')
call CheckGroup(22, 'iApply', 'pdlCommand')
call CheckGroup(23, 'in', 'pdlProcedure')
call CheckGroup(23, 'iRead', 'pdlName')

call setline(24, ['proc ::demo::regexp {x} {iWrite r 1; iApply}',
      \ 'namespace eval demo::regexp {iReset}', 'proc regsub {} {iReset}',
      \ 'set result [::regexp {iRead; # iWrite} $s]; iReset',
      \ 'iApply; regexp {iRead; # iWrite} $s; iReset'])
call CheckGroup(24, 'iWrite', 'pdlCommand')
call CheckGroup(24, 'iApply', 'pdlCommand')
for row in range(25, 28)
  call CheckGroup(row, 'iReset', 'pdlCommand')
endfor
call CheckGroup(27, 'iRead', '')
call CheckGroup(28, 'iRead', '')

call setline(29, ['proc $name in {iRead r 1; iApply}',
      \ 'proc ${name} ni {iWrite r 0; iReset}', 'if {$::mode in {iWrite; # iRead}} {iApply}',
      \ 'string is integer -strict 42', 'string equal yes false',
      \ 'if {$ns::mode ni {iCall iRead}} {iReset}'])
call CheckGroup(29, 'iRead', 'pdlCommand')
call CheckGroup(30, 'iWrite', 'pdlCommand')
call CheckGroup(31, 'iRead', '')
call CheckGroup(31, 'iApply', 'pdlCommand')
call CheckGroup(32, '42', 'tclNumber')
call CheckGroup(33, 'false', 'tclBoolean')
call CheckGroup(34, 'iCall', '')

call setline(35, ['proc info exists {iRead r 0; iApply}',
      \ 'proc a::string match {iReset}', 'iCall p [expr {$x in {iRead iWrite}}] iReset'])
call CheckGroup(35, 'iRead', 'pdlCommand')
call CheckGroup(36, 'iReset', 'pdlCommand')
call CheckGroup(37, 'iRead', 'tclEmbeddedStatement')
call CheckGroup(37, 'iReset', 'pdlName')

call setline(38, ['if {$x in {0b1 1} && $ARGS(expect) ni {pass fail}} {iApply}',
      \ 'regexp {0b.*1} $s; iReset'])
call CheckGroup(38, '0b1', 'pdlNumber')
call CheckGroup(38, '1}', 'tclNumber')
call CheckGroup(38, '$ARGS', 'tclVarRef')
call CheckGroup(38, 'iApply', 'pdlCommand')
call CheckGroup(39, '1', '')

let saved_col = &l:synmaxcol
setlocal synmaxcol=0
call setline(40, ['if {$arr(' . repeat('a', 16384) . ') in {iRead}} {iApply}',
      \ 'if {$ns' . repeat('::a', 16384) . ' ni {iRead}} {iApply}',
      \ 'string match' . repeat(' ', 16384) . '{iRead; # iReset} $s; iApply'])
for row in range(40, 42)
  call CheckGroup(row, 'iRead', '')
  call CheckGroup(row, 'iApply', 'pdlCommand')
endfor
let &l:synmaxcol = saved_col

" IEEE 8.2. Braced strings and list elements cannot start Tcl scripts.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/data-boundaries.pdl')
let row = 1
for cmd in ['string length', 'string tolower', 'string range', 'string replace',
      \ 'string compare -nocase x', 'string is double -strict', 'scan', 'split',
      \ 'lrange', 'lsearch -exact $xs', 'info commands']
  let args = get({'string range': ' 0 end', 'string replace': ' 0 end',
        \ 'lrange': ' 0 end', 'scan': ' %s'}, cmd, '')
  call setline(row, ['set n [' . cmd . ' {iRead; # iWrite}' . args . ']; iApply',
        \ 'iCall f [::' . cmd . ' {iRead ] [}' . args . '; iGetStatus] iWrite; iReset'])
  call CheckGroup(row, 'iRead', '')
  call CheckGroup(row, 'iWrite', '')
  call CheckGroup(row, 'iApply', 'pdlCommand')
  call CheckGroup(row + 1, 'iRead', 'tclEmbeddedStatement')
  call CheckGroup(row + 1, 'iGetStatus', 'pdlCommand')
  call CheckGroup(row + 1, 'iWrite', 'pdlName')
  call CheckGroup(row + 1, 'iReset', 'pdlCommand')
  let row += 2
endfor
for cmd in ['format {%s %s}', 'string equal -nocase', 'string map', 'regsub -all x',
      \ 'regexp -nocase --', 'dict set d', 'dict filter $d key', 'split']
  call setline(row, [cmd . ' x]y {iRead; # iWrite}; iApply',
        \ 'set n [iReset; ' . cmd . ' x y]suffix; iGetReadData r -hex]tail'])
  call CheckGroup(row, 'iRead', '')
  call CheckGroup(row, 'iWrite', '')
  call CheckGroup(row, 'iApply', 'pdlCommand')
  call CheckGroup(row + 1, 'iGetReadData', 'pdlCommand')
  call CheckGroup(row + 1, '-hex', '')
  let row += 2
endfor
call setline(row, ['string compare -nocase a b', 'string is double -strict $n',
      \ 'string tolower \', '  {iRead; # text}; iApply', 'proc scan {} {iWrite r 1}',
      \ 'dict for {k v} $d {iApply}', 'dict filter $d script {k v} {iGetStatus}'])
call CheckGroup(row, '-nocase', 'tcltkSwitch')
call CheckGroup(row + 1, '-strict', 'tcltkSwitch')
call CheckGroup(row + 3, 'iRead', '')
call CheckGroup(row + 3, 'iApply', 'pdlCommand')
call CheckGroup(row + 4, 'iWrite', 'pdlCommand')
call CheckGroup(row + 5, 'iApply', 'pdlCommand')
call CheckGroup(row + 6, 'iGetStatus', 'pdlCommand')
let row += 7
for cmd in ['regexp -nocase', 'string match -nocase', 'string is integer -strict', 'return -code']
  call setline(row, [cmd . ']tail; iApply', 'set v [' . cmd . ']tail; iApply'])
  call CheckGroup(row, '-', '')
  call CheckGroup(row + 1, '-', 'tcltkSwitch')
  let row += 2
endfor
call setline(row, ['set x [iReset; list a]; iGetReadData reg -hex]tail',
      \ 'set x [', '  list a]; iGetReadData reg -hex]tail',
      \ 'string is unknown -strict $s'])
call CheckGroup(row, '-hex', '')
call CheckGroup(row + 2, '-hex', '')
call CheckGroup(row + 3, '-strict', '')
call setline(row + 4, ['namespace eval list {iWrite r 1; iApply}',
      \ 'set x [namespace eval ::list {iRead r; iGetStatus}]',
      \ 'set x [iReset; ::list iRead iWrite]'])
call CheckGroup(row + 4, 'iWrite', 'pdlCommand')
call CheckGroup(row + 4, 'iApply', 'pdlCommand')
call CheckGroup(row + 5, 'iRead', 'pdlCommand')
call CheckGroup(row + 5, 'iGetStatus', 'pdlCommand')
call CheckGroup(row + 6, 'iRead', 'pdlName')
call CheckGroup(row + 6, 'iWrite', 'pdlName')
let row += 7
call setline(row, ['dict create {*}{iRead; #}; iApply',
      \ 'set v [dict create {*}{k {iRead; #}}]; iApply',
      \ 'dict set d {*}"k [iGetStatus]"; iApply',
      \ 'string equal x}y {iRead; # iWrite}; iApply',
      \ 'set x [string equal x}y {iRead; # iWrite}]; iApply',
      \ 'dict set d x}y {iRead; # iWrite}; iApply',
      \ 'if {1} {string length $s}; iApply',
      \ 'set x [if {1} {dict get $d k}]; iApply'])
for n in range(row, row + 7)
  call CheckGroup(n, 'iApply', 'pdlCommand')
  if stridx(getline(n), 'iRead') >= 0
    call CheckGroup(n, 'iRead', '')
  endif
endfor
call CheckGroup(row + 2, 'iGetStatus', 'pdlCommand')
let row += 8
call setline(row, ['string compare -length 1 -nocase a b',
      \ 'string is integer -failindex pos -strict $s',
      \ 'regexp -start 1 -nocase x $s',
      \ 'set x [regsub -all -start $offset -nocase x $s y]',
      \ 'string equal -length [iGetStatus] \', '  -nocase a b',
      \ 'string equal -length 1 -- -nocase', 'regexp -- -nocase $s'])
for n in [row, row + 2, row + 3, row + 5]
  call CheckGroup(n, '-nocase', 'tcltkSwitch')
endfor
call CheckGroup(row + 1, '-strict', 'tcltkSwitch')
call CheckGroup(row + 3, '$offset', 'tclVarRef')
call CheckGroup(row + 4, 'iGetStatus', 'pdlCommand')
call CheckGroup(row + 6, '-nocase', '')
call CheckGroup(row + 7, '-nocase', '')
call setline(row + 8, ['string equal -length 1 a b',
      \ 'string compare -nocase -length $n a b',
      \ 'string is integer -strict -failindex pos $v'])
call CheckGroup(row + 8, '-length', 'tcltkSwitch')
call CheckGroup(row + 9, '-length', 'tcltkSwitch')
call CheckGroup(row + 10, '-failindex', 'tcltkSwitch')
call CheckGroup(row + 2, '-start', 'tcltkSwitch')

" Generated Tessent scripts nest Shell queries inside Tcl and PDL commands.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/shell.pdl')
let queries = {
      \ 'getenv': 'default boolean_default',
      \ 'display_message': 'error warning info note screen_only abort',
      \ 'add_config_message': 'error warning info note display config_object',
      \ 'get_config_elements': 'hierarchical in in_wrappers partition count type filter regexp nocase silent',
      \ 'get_config_value': 'in_wrapper time_unit number_format reference_name reference_object'
      \   . ' parent_name parent_object type name id value_id value_as_list is_specified has_inherited_default'
      \   . ' id_count value_count exists root_name root_object leaf_name base_name meta_name meta_object'
      \   . ' meta_id partition_name default_value comment tolower toupper file_name object partition silent',
      \ 'get_icl_instances': 'hierarchical of_module of_modules parent_of_instances below_instances'
      \   . ' of_pins of_instances filter regexp nocase silent',
      \ 'get_icl_modules': 'of_instances below_instances of_modules parameterized_views_of_modules filter regexp nocase silent',
      \ 'get_name_list': 'from_object_names language remove_escaping silent',
      \ 'get_single_name': 'from_object_name language remove_escaping silent',
      \ 'get_single_attribute_value': 'name is_specified',
      \ 'get_iclock_option': 'overridden source source_type freq_multiplier freq_divider period in traversed_pins error_list',
      \ 'get_current_design': 'icl top_config_dictionary created_from_tcd created_from_icl',
      \ 'get_pattern_set_option': 'timeplate_name tester_period time_unit cycles tck_ratio initial_ireset'
      \   . ' active_scan_interfaces network_end_state tap_start_state tap_end_state saved',
      \ 'get_logic_bist_pattern_data': 'design_name mode_name pattern_id begin_pattern end_pattern'
      \   . ' sim_monitor warmup_pattern_cnt scan_unload_values diag_mode',
      \ 'catch_output': '', 'foreach_in_collection': '', 'sizeof_collection': '',
      \ 'get_instrument_parent_icl_module_list': ''}
for [name, switches] in items(queries)
  call setline(1, ['set x [' . name . ' $obj]; iApply', 'iCall ' . name . ' iRead',
        \ 'iWrite ' . name . ' 1', 'iNote "' . name . '"', '# ' . name,
        \ 'proc ' . name . ' {} {iApply}'])
  call CheckGroup(1, name, 'tclCommand')
  call CheckGroup(1, '$obj', 'tclVarRef')
  call CheckGroup(1, 'iApply', 'pdlCommand')
  call CheckGroup(2, name, 'pdlProcedure')
  call CheckGroup(2, 'iRead', 'pdlName')
  call CheckGroup(3, name, 'pdlName')
  call CheckGroup(4, name, 'tclString')
  call CheckGroup(5, name, 'tclComment')
  call CheckGroup(6, name, '')
  for switch in split(switches)
    call setline(7, name . ' -' . switch . '; iApply')
    call CheckGroup(7, '-' . switch, 'pdlShellOption')
    call CheckGroup(7, 'iApply', 'pdlCommand')
  endfor
endfor
call setline(1, ['display_message -error "iApply -warning"; iReset',
      \ 'set x [get_single_name [get_icl_modules -of_instances [get_icl_scope -iPrefix]]]',
      \ 'set c [get_icl_instances [list $path] -filter {name == "-silent"} -silent]',
      \ 'iNote "clock [get_iclock_option $pin -period -in ns] ready"',
      \ 'get_config_elements -partition tcd \', '  -silent; iRead r',
      \ 'get_config_value -id_suffix foo', 'puts -error', 'iRead r -silent',
      \ 'display_message {-error iRead}; iApply', 'set x [list -filter -silent]'])
call CheckGroup(1, '-error', 'pdlShellOption')
call CheckGroup(1, '-warning', 'tclString')
call CheckGroup(1, 'iReset', 'pdlCommand')
call CheckGroup(2, '-of_instances', 'pdlShellOption')
call CheckGroup(2, '-iPrefix', 'pdlOption')
call CheckGroup(3, '-filter', 'pdlShellOption')
call CheckGroup(3, '-silent"', 'pdlMessage')
call CheckGroup(3, '-silent]', 'pdlShellOption')
call CheckGroup(4, '-period', 'pdlShellOption')
call CheckGroup(4, '-in', 'pdlShellOption')
call CheckGroup(4, 'ready', 'tclString')
call CheckGroup(5, '-partition', 'pdlShellOption')
call CheckGroup(5, '\', 'tclLineContinue')
call CheckGroup(6, '-silent', 'pdlShellOption')
call CheckGroup(6, 'iRead', 'pdlCommand')
call CheckGroup(7, '-id', '')
call CheckGroup(8, '-error', '')
call CheckGroup(9, '-silent', '')
call CheckGroup(10, '-error', 'pdlMessage')
call CheckGroup(10, 'iApply', 'pdlCommand')
call CheckGroup(11, '-filter', '')
call setline(12, ['foreach display_message $msgs { iWrite r 1; iApply }',
      \ 'proc get_name_list {} {iRead x; iApply}', 'dict set d display_message -error',
      \ 'lappend messages display_message -error', 'iApply;  display_message -error "note"',
      \ 'if {$ok} { display_message -warning "note" }',
      \ 'display_message prefix{value -warning; iApply', 'iWrite r 0x3',
      \ 'display_message-extra -error', 'display_message prefix"value -error; iReset',
      \ 'display_message \', '"iRead" -warning; iApply'])
call CheckGroup(12, 'display_message', '')
call CheckGroup(12, 'iWrite', 'pdlCommand')
call CheckGroup(13, 'get_name_list', '')
call CheckGroup(13, 'iRead', 'pdlCommand')
call CheckGroup(14, '-error', '')
call CheckGroup(15, '-error', '')
call CheckGroup(16, '-error', 'pdlShellOption')
call CheckGroup(17, '-warning', 'pdlShellOption')
call CheckGroup(18, '-warning', 'pdlShellOption')
call CheckGroup(18, 'iApply', 'pdlCommand')
call CheckGroup(19, 'iWrite', 'pdlCommand')
call CheckGroup(20, 'display_message', '')
call CheckGroup(21, '-error', 'pdlShellOption')
call CheckGroup(21, 'iReset', 'pdlCommand')
call CheckGroup(23, 'iRead', 'tclString')
call CheckGroup(23, '-warning', 'pdlShellOption')
call CheckGroup(23, 'iApply', 'pdlCommand')
for header in ['catch_output', 'foreach_in_collection pin $ports',
      \ 'foreach_in_collection pin [get_icl_instances -silent]']
  let row = line('$') + 1
  call setline(row, [header . ' {# "iWrite', '  iRead r', '}', 'iApply'])
  call CheckGroup(row, 'iWrite', 'tclComment')
  call CheckGroup(row + 1, 'iRead', 'pdlCommand')
  call CheckGroup(row + 3, 'iApply', 'pdlCommand')
endfor
" catch_output evaluates its first word as a script. Options follow that word.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/catch-output.pdl')
call setline(1, ['catch_output {iRead r; iApply} -output log -result value -tee; iReset',
      \ 'if {[catch_output {set x [iGetReadData r -hex]} -result res]} {iApply}',
      \ 'catch_output {if {$ok} {iWrite x 1}; iApply} -tee',
      \ 'catch_output $cmd -output log', 'catch_output "iRead r" -result value',
      \ 'catch_output {iNote "-tee"} \', '  -output log', 'iReset',
      \ 'puts -tee', 'set flags [list -output log]', 'catch_output {iApply} -tee-more',
      \ 'catch_output {# "iWrite', '  iApply', '} -result result; iRead r'])
call CheckGroup(1, 'iRead', 'pdlCommand')
call CheckGroup(1, 'iApply', 'pdlCommand')
call CheckGroup(1, '-output', 'pdlShellOption')
call CheckGroup(1, '-result', 'pdlShellOption')
call CheckGroup(1, '-tee', 'pdlShellOption')
call CheckGroup(1, 'iReset', 'pdlCommand')
call CheckGroup(2, 'iGetReadData', 'pdlCommand')
call CheckGroup(2, '-hex', 'pdlOption')
call CheckGroup(2, '-result', 'pdlShellOption')
call CheckGroup(2, 'iApply', 'pdlCommand')
call CheckGroup(3, 'iWrite', 'pdlCommand')
call CheckGroup(3, '-tee', 'pdlShellOption')
call CheckGroup(4, '$cmd', 'tclVarRef')
call CheckGroup(4, '-output', 'pdlShellOption')
call CheckGroup(5, 'iRead', 'tclString')
call CheckGroup(5, '-result', 'pdlShellOption')
call CheckGroup(6, '-tee', 'tclString')
call CheckGroup(7, '-output', 'pdlShellOption')
call CheckGroup(8, 'iReset', 'pdlCommand')
call CheckGroup(9, '-tee', '')
call CheckGroup(10, '-output', '')
call CheckGroup(11, '-tee', '')
call CheckGroup(12, 'iWrite', 'tclComment')
call CheckGroup(13, 'iApply', 'pdlCommand')
call CheckGroup(14, '-result', 'pdlShellOption')
call CheckGroup(14, 'iRead', 'pdlCommand')
call setline(15, ['catch_output iApply -tee', 'catch_output [list iApply] -output log',
      \ 'catch_output \', '  {iApply} -result result', 'catch_output {set x \}; iApply} -tee',
      \ 'catch_output {set x \{; iApply} -output log', 'proc name {} {iReset}'])
call CheckGroup(15, 'iApply', 'pdlCommand')
call CheckGroup(15, '-tee', 'pdlShellOption')
call CheckGroup(16, 'list', 'tclCommand')
call CheckGroup(16, '-output', 'pdlShellOption')
call CheckGroup(17, '\', 'tclLineContinue')
call CheckGroup(18, '-result', 'pdlShellOption')
call CheckGroup(19, '-tee', 'pdlShellOption')
call CheckGroup(20, '-output', 'pdlShellOption')
call CheckGroup(21, '{}', '')
call CheckGroup(21, 'iReset', 'pdlCommand')
call setline(22, ['::catch_output ns::run -tee', 'catch_output $cmd(name) -tee',
      \ 'catch_output {if {$ok} {# iReset', '  iApply', '}} -tee; iRead r',
      \ 'catch_output {foreach_in_collection x $objs {# iRead', '  iReset', '}} -output out',
      \ 'catch_output {lappend msgs {# ok}; iApply} -tee; iReset', 'proc name {} {iReset}'])
call CheckGroup(22, 'catch_output', 'tclCommand')
call CheckGroup(22, '-tee', 'pdlShellOption')
call CheckGroup(23, '-tee', 'pdlShellOption')
call CheckGroup(24, 'iReset', 'tclComment')
call CheckGroup(25, 'iApply', 'pdlCommand')
call CheckGroup(26, '-tee', 'pdlShellOption')
call CheckGroup(26, 'iRead', 'pdlCommand')
call CheckGroup(27, 'iRead', 'tclComment')
call CheckGroup(28, 'iReset', 'pdlCommand')
call CheckGroup(29, '-output', 'pdlShellOption')
call CheckGroup(30, 'iApply', 'pdlCommand')
call CheckGroup(30, '-tee', 'pdlShellOption')
call CheckGroup(30, 'iReset', 'pdlCommand')
call CheckGroup(31, '{}', '')
" Even backslash runs end the command. Odd runs continue its arguments.
" Long runs must not exhaust maxmempattern.
call append(line('$'), '')
for cr in ['', "\r"]
  for n in [1, 2, 3, 4, 1024, 1025]
    let start = line('$')
    let tail = repeat('\', n) . cr
    call setline(start, ['display_message path' . tail, '  -warning', 'iApply',
          \ 'iScan tap 8 -si 0xFF' . tail, '  -so {12 34}', 'iReset',
          \ '# note' . tail, 'iRead r', 'iApply', ''])
    call CheckGroup(start + 1, '-warning', n % 2 ? 'pdlShellOption' : '')
    call CheckGroup(start + 2, 'iApply', 'pdlCommand')
    call CheckGroup(start + 4, '{12', n % 2 ? 'pdlNumber' : '')
    call CheckGroup(start + 5, 'iReset', 'pdlCommand')
    call CheckGroup(start + 7, 'iRead', n % 2 ? 'tclComment' : 'pdlCommand')
    call CheckGroup(start + 8, 'iApply', 'pdlCommand')
  endfor
endfor
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/scope-paths.pdl')
call setline(1, ['iCall [get_icl_scope -icall].iApply iRead',
      \ 'iPrefix [get_icl_scope].iReset', 'iWrite [get_icl_scope -iCall].iRead iApply',
      \ 'iProc [get_icl_scope -icall].iApply {iWrite} { iReset }',
      \ 'iCall [get_icl_scope \', '  -iCall].iApply iRead',
      \ 'puts "[get_icl_scope -icall].iApply"'])
for row in [1, 4, 6]
  call CheckGroup(row, 'iApply', 'pdlProcedure')
endfor
call CheckGroup(1, 'get_icl_scope', 'tclCommand')
call CheckGroup(1, '-icall', 'pdlOption')
call CheckGroup(1, 'iRead', 'pdlName')
call CheckGroup(2, 'iReset', 'pdlName')
call CheckGroup(3, 'iRead', 'pdlName')
call CheckGroup(3, 'iApply', 'pdlName')
call CheckGroup(4, 'iWrite', 'pdlName')
call CheckGroup(4, 'iReset', 'pdlCommand')
call CheckGroup(5, '\', 'tclLineContinue')
call CheckGroup(6, '-iCall', 'pdlOption')
call CheckGroup(6, 'iRead', 'pdlName')
call CheckGroup(7, 'iApply', 'tclString')

" The syntax inventory includes IEEE options even where tools omit them.
let options = split('version iProcNameSpace sync ir chain si so stable capture update'
      \ . ' broadcast together source freqMultiplier freqDivider tck sck time begin end'
      \ . ' comment status bin hex dec clear quit LastWrittenValue LastReadValue LastMiscompareValue'
      \ . ' end_in_pause persistent ignore_when_value_already_present skip_model_state_simulation'
      \ . ' period error_on_conflict after release not_persistent')
call setline(1, map(copy(options), '"  -" . v:val'))
for i in range(len(options))
  call CheckGroup(i + 1, '-' . options[i], 'pdlOption')
endfor
" A known switch prefix does not make the whole Tcl word a switch.
call setline(1, map(copy(options), '"  -" . v:val . "-extra"'))
for i in range(len(options))
  call CheckGroup(i + 1, '-' . options[i], '')
endfor
call setline(1, ['iScan tap -si=0b1 -ir.bad', 'iApply -together; iReset -sync$tag',
      \ 'iProc p {} {iReset -sync}', 'iRunLoop -tck\', '  4'])
call CheckGroup(1, '-si', '')
call CheckGroup(1, '-ir', '')
call CheckGroup(2, '-together', 'pdlOption')
call CheckGroup(2, '-sync', '')
call CheckGroup(3, '-sync', 'pdlOption')
call CheckGroup(4, '-tck', 'pdlOption')
call setline(1, ['iNote -comment]extra', 'iNote -status}more', 'iNote -status{foo}bar',
      \ 'set x [iGetReadData reg -hex]suffix', 'set x "[iGetReadData reg -bin]suffix"',
      \ 'iProc p {} {if {$ok} {iReset -sync}}', 'set x "[iGetReadData reg \',
      \ '  -hex]suffix"', 'set x [iGetReadData \', '  reg -bin]suffix'])
" Discard cached line starts from the previous single-line switch cases.
syntax sync fromstart
call CheckGroup(1, '-comment', '')
call CheckGroup(2, '-status', '')
call CheckGroup(3, '{foo}', '')
call CheckGroup(4, '-hex', 'pdlOption')
call CheckGroup(5, '-bin', 'pdlOption')
call CheckGroup(6, '-sync', 'pdlOption')
call CheckGroup(8, '-hex', 'pdlOption')
call CheckGroup(10, '-bin', 'pdlOption')
call setline(1, ['iNote "-after -period"', '# -not_persistent',
      \ 'iOverrideScanInterface s -captureEn on -updateEn off'])
call CheckGroup(1, '-after', 'tclString')
call CheckGroup(2, '-not_persistent', 'tclComment')
call CheckGroup(3, '-captureEn', '')
call CheckGroup(3, '-updateEn', '')

" IEEE 7.6(k). Cross keyword spellings with name, procedure and text positions.
let targets = filter(readfile(cases . 'upstream/pdl/block_review/keyword_names.pdl'),
      \ 'v:val =~# "^iWrite "')
call assert_equal(26, len(targets))
let operands = map(targets, 'split(v:val)[1]') + commands
      \ + split('iTopProc X Z STD_1687_2014 list if set for puts')
let forms = {
      \ 'pdlProcedure': ['iProc @ {} {iApply}', 'iTopProc @ {} {iApply}',
      \   'iCall @ r', 'iCall ns::@', 'iCall a.b.@', 'iCall a.b.ns::@'],
      \ 'pdlBareMessage': ['iNote -status @', 'iSetFail @ -quit'],
      \ 'pdlName': ['iProcsForModule @ -iProcNameSpace ns', 'iProcsForModule M -iProcNameSpace @',
      \   'iProc f {@} {iApply}', 'iProc f {{@ 1}} {iApply}', 'iProc f {{x @}} {iApply}',
      \   'iUseProcNameSpace @', 'iPrefix @', 'iCall f @', 'iRead @ 0xA', 'iRead r @',
      \   'iWrite @ 0xA', 'iWrite r @', 'iWrite a.@ 1', 'iRead a.@ 1', 'iWrite @\[3:0\] 0b1111',
      \   'iRead [format %s $unit].@ 1', 'iWrite [dict get $d [list key]].r @',
      \   'iProcsForModule [format %s $ns]::@', 'iCall run [list reg][7:0] @',
      \   'iScan [format %s $unit].@ 8 -si {0xA B}', 'iRead [list reg](7:0) @',
      \   'iRead [$cmd $arg].@ 1', 'iRead [[list format] %s $unit].@ 1',
      \   'iRead [_lookup $unit].@ 1', 'iWrite [list reg][$hi:$lo] @',
      \   'iScan @ 8 -si {12 34}', 'iScan -ir @ 8 -si 0xA', 'iScan s -chain @ 8 -so {12 34}',
      \   'iOverrideScanInterface @ -capture on', 'iOverrideScanInterface a @ -update on',
      \   'iClock @', 'iClockOverride @ -source c', 'iClockOverride c -source @',
      \   'iRunLoop 4 -sck @', 'iTake @', 'iRelease @', 'iState @ 0b1',
      \   'iGetReadData @ -hex', 'iGetReadData s -chain @ -bin',
      \   'iGetMiscompares @ -dec', 'iGetMiscompares s -chain @ -hex',
      \   'iCall run [iGetReadData @ -hex]', 'iCall run [iGetMiscompares @ -bin]',
      \   'iForcePort @ Z', 'iComparePort @ X', 'iPulseClock @']}
for [expected, templates] in items(forms)
  for template in templates
    let column = stridx(template, '@') + 1
    let lines = []
    for word in operands
      call extend(lines, [substitute(template, '@', word, ''), 'iApply'])
    endfor
    call setline(1, lines)
    for i in range(len(operands))
      let row = 2 * i + 1
      call assert_equal('pdlCommand', synIDattr(synID(row, 1, 1), 'name'), getline(row))
      for col in [column, column + strlen(operands[i]) - 1]
        call assert_equal(expected, synIDattr(synID(row, col, 1), 'name'), getline(row))
      endfor
      call assert_equal('pdlCommand', synIDattr(synID(row + 1, 1, 1), 'name'), getline(row))
    endfor
  endfor
endfor
call setline(1, ['iRead top.iCall[3:0] iApply; iWrite r 0b1',
      \ 'set value "[iGetReadData child.iApply -hex]"',
      \ 'iProcsForModule iRead -iProcNameSpace iWrite',
      \ 'iScan -ir iReset -chain iClock 8 -si {0xA B}',
      \ 'iClockOverride iTake -source iRelease -freqDivider 2',
      \ 'iRunLoop 5 -sck iMerge', 'iWrite $reg $value', 'iCall $proc',
      \ 'iForcePort iProc -release', 'iRead r(7:0) 0XFF'])
call CheckGroup(1, 'iCall', 'pdlName')
call CheckGroup(1, 'iApply', 'pdlName')
call CheckGroup(1, 'iWrite', 'pdlCommand')
call CheckGroup(2, 'iApply', 'pdlName')
call CheckGroup(2, '-hex', 'pdlOption')
call CheckGroup(3, 'iRead', 'pdlName')
call CheckGroup(3, 'iWrite', 'pdlName')
call CheckGroup(4, '-ir', 'pdlOption')
call CheckGroup(4, 'iReset', 'pdlName')
call CheckGroup(4, 'iClock', 'pdlName')
call CheckGroup(4, 'B}', 'pdlNumber')
call CheckGroup(5, 'iTake', 'pdlName')
call CheckGroup(5, 'iRelease', 'pdlName')
call CheckGroup(5, '-freqDivider', 'pdlOption')
call CheckGroup(6, 'iMerge', 'pdlName')
call CheckGroup(7, '$reg', 'tclVarRef')
call CheckGroup(7, '$value', 'tclVarRef')
call CheckGroup(8, '$proc', 'tclVarRef')
call CheckGroup(9, 'iProc', 'pdlName')
call CheckGroup(9, '-release', 'pdlOption')
call CheckGroup(10, '0XFF', 'pdlNumber')
" IEEE 7.7 vector_id and literal square brackets in Tcl words.
let properties = json_decode(join(readfile(cases . 'standard/pdl/syntax_properties.json'), "\n"))
let vectors = properties.objects.valid + ['r(7:0)', 'r[7:0]', 'r\[7:0\]', 'r\[0]',
      \ 'r\[$high:$low\]', 'r($hi:0b0)']
call setline(1, map(copy(vectors), '"iCall run " . v:val . " iApply"'))
for i in range(len(vectors))
  call CheckGroup(i + 1, 'iApply', 'pdlName')
endfor
call setline(1, ['iWrite r\[0x7:0b0\] 0b[dict get $v bits]', 'iWrite r\[$hi:$lo\] \',
      \ '  iRead; iApply', 'iCall f [iGetReadData r\[7:0\] -hex] iReset',
      \ 'iNote "r\[3\] iRead"', 'iCall run {r\[0\] iRead}',
      \ 'iWrite r[0b$hi:0] iRead', 'iWrite r(0x$bit) iRead'])
call CheckGroup(1, '0x7', 'pdlNumber')
call CheckGroup(1, '0b[', 'pdlNumber')
call CheckGroup(1, 'dict', 'tclCommand')
call CheckGroup(2, '$hi', 'tclVarRef')
call CheckGroup(2, '$lo', 'tclVarRef')
call CheckGroup(3, 'iRead', 'pdlName')
call CheckGroup(3, 'iApply', 'pdlCommand')
call CheckGroup(4, '-hex', 'pdlOption')
call CheckGroup(4, 'iReset', 'pdlName')
call CheckGroup(5, 'iRead', 'tclString')
call CheckGroup(6, 'iRead', 'pdlMessage')
call CheckGroup(7, '0b', 'pdlNumber')
call CheckGroup(7, '$hi', 'tclVarRef')
call CheckGroup(7, 'iRead', 'pdlName')
call CheckGroup(8, '0x', 'pdlNumber')
call CheckGroup(8, 'iRead', 'pdlName')
" Tcl may compute either endpoint of a level-1 vector.
call setline(1, ['iWrite [list reg]([expr {$n - 1}]:0) iRead; iApply',
      \ 'iWrite [list reg]\[[expr {$n - 1}]:0\] iRead; iApply',
      \ 'iWrite reg(7:[expr {[llength $bits] - 1}]) iRead; iApply',
      \ 'iWrite reg\[$hi:[expr {$n - 1}]\] iRead; iApply'])
for row in range(1, 4)
  call CheckGroup(row, 'expr', 'tclCommand')
  call CheckGroup(row, 'iRead', 'pdlName')
  call CheckGroup(row, 'iApply', 'pdlCommand')
endfor
call CheckGroup(3, 'llength', 'tclCommand')
call CheckGroup(4, '$hi', 'tclVarRef')
call setline(1, ['iCall run [list unit]\[0\].iWrite iApply; iReset',
      \ 'iWrite unit(0).iWrite iApply; iReset',
      \ 'iCall run unit[0].iScan iApply; iReset'])
for row in range(1, 3)
  call CheckGroup(row, row == 3 ? 'iScan' : 'iWrite iApply', 'pdlName')
  call CheckGroup(row, 'iApply', 'pdlName')
  call CheckGroup(row, 'iReset', 'pdlCommand')
endfor
" Malformed ranges must not extend the name context.
let broken = ['r[7)', 'r(7]', 'r[1:]', 'r[1:2:3]', 'r[0]tail', 'r[0b2]', 'r[0xG]',
      \ 'r[$hi:]', 'r[$hi:$lo:0]', 'r[$hi:0)']
call setline(1, map(copy(broken), '"iWrite " . v:val . " iRead"'))
for i in range(len(broken))
  call CheckGroup(i + 1, 'iRead', 'pdlCommand')
endfor
call setline(1, ['iWrite r "iApply -hex"', 'iWrite reg(3) "iCall $value"',
      \ 'iRead "iWrite"', 'iCall "iRead"', 'iWrite r [iGetReadData ctrl -hex]',
      \ 'iRead x(3) iApply', 'iRead r -hex', 'iRead r -hexExtra',
      \ 'iWrite r "data [iGetStatus] iApply"'])
call CheckGroup(1, 'iApply', 'tclString')
call CheckGroup(1, '-hex', 'tclString')
call CheckGroup(2, 'iCall', 'tclString')
call CheckGroup(2, '$value', 'tclVarRef')
call CheckGroup(3, 'iWrite', 'tclString')
call CheckGroup(4, 'iRead', 'tclString')
call CheckGroup(5, 'iGetReadData', 'pdlCommand')
call CheckGroup(6, 'iApply', 'pdlName')
call CheckGroup(7, '-hex', 'pdlOption')
call CheckGroup(8, '-hexExtra', '')
call CheckGroup(9, 'iGetStatus', 'pdlCommand')
call CheckGroup(9, 'iApply', 'tclString')

" Only an explicit continuation takes a pending name across a newline.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/continued.pdl')
call setline(1, ['iCall \', '  child.ns::iRead', 'iProc \', '  iWrite {} {}',
      \ 'iTopProc \', '  \', '  configure {} {}', 'iCall', 'iApply',
      \ 'iWrite \', ' iScan 0b1', 'iRead', 'iReset',
      \ 'iCall \', ' $dynamic', 'iCall iRead; iApply'])
call CheckGroup(1, '\', 'tclLineContinue')
call CheckGroup(2, 'iRead', 'pdlProcedure')
call CheckGroup(4, 'iWrite', 'pdlProcedure')
call CheckGroup(7, 'configure', 'pdlProcedure')
call CheckGroup(9, 'iApply', 'pdlCommand')
call CheckGroup(11, 'iScan', 'pdlName')
call CheckGroup(13, 'iReset', 'pdlCommand')
call CheckGroup(15, '$dynamic', 'tclVarRef')
call CheckGroup(16, 'iRead', 'pdlProcedure')
call CheckGroup(16, 'iApply', 'pdlCommand')
" IEEE 7.6 and 7.7 allow CRLF for both line endings and continuations.
" Leave the last line LF-only, as in the mixed ICL fixture.
for mode in [0, 1]
  let g:icl_pdl_modern_syntax_groups = mode
  execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/computed-index-' . mode . '.pdl')
  " IEEE 7.6(k), 7.7 and 8.2. Tcl owns the substitution inside an index.
  for [open, close] in [['(', ')'], ['[', ']'], ['\[', '\]']]
    for eol in ['', "\r"]
      let target = 'iWrite [list reg]' . open
      let rest = close . ' iRead; iApply'
      call setline(1, [target . '[expr \' . eol, '  {$n - 1}]:0' . rest,
            \ target . '7:[expr {$n \' . eol, '  - 1}]' . rest,
            \ target . '[expr {[llength [list $n]] - 1}]:[lindex {0 ]} 0]' . rest,
            \ target . '[llength [list a', ']]:0' . close . '.iScan iRead; iApply',
            \ 'iCall run [[list format] %s $unit].iWrite iRead; iApply'])
      syntax sync fromstart
      call CheckGroup(1, 'expr', 'tclCommand')
      for row in [2, 4, 5, 7, 8]
        call CheckGroup(row, 'iRead', 'pdlName')
        call CheckGroup(row, 'iApply', 'pdlCommand')
      endfor
      call CheckGroup(2, '$n', 'tclVarRef')
      call CheckGroup(5, 'llength', 'tclCommand')
      call CheckGroup(5, 'lindex', 'tclCommand')
      call CheckGroup(7, 'iScan', 'pdlName')
      call CheckGroup(8, 'iWrite', 'pdlName')
      call setline(9, ['iForcePort pin' . open . '[expr {($n + 1) \' . eol,
            \ '  - 1}]' . close . ' Z; iApply',
            \ target . '[expr 1]:0x[format %X $lo]' . rest,
            \ target . '[lindex {3 ) \' . eol, '  2} 0]:0' . rest])
      call CheckGroup(10, 'Z', 'pdlPortValue')
      call CheckGroup(10, 'iApply', 'pdlCommand')
      call CheckGroup(11, '0x', 'pdlNumber')
      call CheckGroup(11, 'iRead', 'pdlName')
      call CheckGroup(13, 'iRead', 'pdlName')
      call CheckGroup(13, 'iApply', 'pdlCommand')
    endfor
  endfor
  call setline(1, ['iWrite r([unfinished) iRead', 'dict set d key {iWrite}; iApply',
        \ 'iRead $regs([unfinished) 0', 'dict set d key {iRead}; iReset',
        \ 'iRead $regs([unfinished) [expr 0]', 'dict set d key {iWrite}; iApply'])
  syntax sync fromstart
  call CheckGroup(2, 'iWrite', '')
  call CheckGroup(4, 'iRead', '')
  call CheckGroup(6, 'iWrite', '')
  execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/quoted-words-' . mode . '.pdl')
  " Tcl separators before quoted data can be consumed by a pending argument.
  for gap in [" ", "\t", "\x0b", "\x0c", "\r"]
    call setline(1, ['iScan s 8 -si' . gap . '"0xA B" -stable',
          \ 'iScan s 8 -so' . gap . '"$data iWrite"; iApply',
          \ 'iCall f [list' . gap . '"iRead iWrite"] iReset',
          \ 'iForcePort' . gap . '"iWrite iRead" Z; iApply'])
    call CheckGroup(1, '0xA', mode ? 'pdlNumber' : 'tclString')
    call CheckGroup(1, 'B"', mode ? 'pdlNumber' : 'tclString')
    call CheckGroup(1, '-stable', 'pdlOption')
    call CheckGroup(2, '$data', 'tclVarRef')
    call CheckGroup(2, 'iWrite', 'tclString')
    call CheckGroup(2, 'iApply', 'pdlCommand')
    call CheckGroup(3, 'iRead', 'tclString')
    call CheckGroup(3, 'iReset', 'pdlName')
    call CheckGroup(4, 'iWrite', 'tclString')
    call CheckGroup(4, 'Z', 'pdlPortValue')
    call CheckGroup(4, 'iApply', 'pdlCommand')
    " An escaped separator keeps the quote in a bare word.
    for count_slashes in range(1, 4)
      let part = 'x' . repeat('\', count_slashes) . gap
      let item = part . (count_slashes % 2 ? '"' : '"iRead"')
      call setline(5, ['set a [list ' . item . ']; iApply', 'iReset'])
      if count_slashes % 2 == 0
        call CheckGroup(5, 'iRead', 'tclString')
      endif
      call CheckGroup(5, 'iApply', 'pdlCommand')
      call CheckGroup(6, 'iReset', 'pdlCommand')
    endfor
    call setline(7, ['set a x\' . gap . '"; iApply', 'iForcePort x\' . gap . '" Z; iReset'])
    call CheckGroup(7, 'iApply', 'pdlCommand')
    call CheckGroup(8, 'Z', 'pdlPortValue')
    call CheckGroup(8, 'iReset', 'pdlCommand')
  endfor
  " Level 1 iCall arguments can contain escaped Tcl word and command separators.
  for count_slashes in range(1, 4)
    let part = 'iCall f a' . repeat('\', count_slashes)
    call setline(9, [part . ' iApply iRead; iReset',
          \ 'set r [' . part . ';iApply iRead]; iReset'])
    if count_slashes % 2
      call CheckGroup(9, 'iApply', '')
      call CheckGroup(10, 'iApply', '')
      call CheckGroup(10, 'iRead', 'pdlName')
    else
      call CheckGroup(9, 'iApply', 'pdlName')
      call CheckGroup(10, 'iApply', 'pdlCommand')
    endif
    call CheckGroup(9, 'iRead', 'pdlName')
    call CheckGroup(9, 'iReset', 'pdlCommand')
    call CheckGroup(10, 'iReset', 'pdlCommand')
    call setline(11, [part . "\riApply iRead; iReset", part, 'iRead; iReset',
          \ part . "\r", '  iRead; iReset'])
    syntax sync fromstart
    call CheckGroup(11, 'iApply', count_slashes % 2 ? '' : 'pdlName')
    call CheckGroup(11, 'iRead', 'pdlName')
    for row in [13, 15]
      call CheckGroup(row, 'iRead', count_slashes % 2 ? 'pdlName' : 'pdlCommand')
      call CheckGroup(row, 'iReset', 'pdlCommand')
    endfor
  endfor
  call setline(11, ['iProc f {} { iCall g a\ [iGetStatus] iRead; iReset }',
        \ 'iCall f a\;#tail iRead; iReset', 'iCall f a\ "iApply iRead; iReset'])
  call CheckGroup(11, 'iGetStatus', 'pdlCommand')
  for row in range(11, 13)
    call CheckGroup(row, 'iRead', 'pdlName')
    call CheckGroup(row, 'iReset', 'pdlCommand')
  endfor
  " IEEE 7.7. An index touches its target. Separate escaped brackets and
  " a word with an escaped semicolon suffix are literal Tcl data.
  call setline(14, ['iCall f \[7:0\] iRead; iReset',
        \ 'iCall f reg\[7:0\]\;iApply iRead; iReset',
        \ 'iCall f unit\[7:0\].pin iRead; iReset'])
  for row in range(14, 16)
    call CheckGroup(row, '7:0', row == 16 ? 'tclNumber' : '')
    call CheckGroup(row, '0\]', row == 16 ? 'tclNumber' : '')
    call CheckGroup(row, 'iRead', 'pdlName')
    call CheckGroup(row, 'iReset', 'pdlCommand')
  endfor
  call CheckGroup(15, 'iApply', '')
  call CheckGroup(16, 'pin', 'pdlName')
  " A literal suffix keeps the range in the same Tcl word, even when
  " a command supplies one endpoint. The command itself stays active.
  for close in [']', '\]']
    for [bounds, digit] in [['7:0', '7:'], ['[expr 7]:0', '0'], ['7:[expr 0]', '7:']]
      let part = 'iCall f reg\[' . bounds . close
      call setline(17, [part . '\;iApply iRead; iReset',
            \ part . '.pin iRead; iReset'])
      call CheckGroup(17, digit, '')
      call CheckGroup(17, 'iApply', '')
      call CheckGroup(18, digit, 'tclNumber')
      call CheckGroup(18, 'pin', 'pdlName')
      for row in [17, 18]
        if bounds =~ 'expr'
          call CheckGroup(row, 'expr', 'tclCommand')
        endif
        call CheckGroup(row, 'iRead', 'pdlName')
        call CheckGroup(row, 'iReset', 'pdlCommand')
      endfor
    endfor
  endfor
  call setline(17, ['set x "[iCall f reg\[7:0] iWrite"; iReset',
        \ 'set x [iCall f reg\[[expr 7]:0\]\;iApply iRead]; iReset'])
  call CheckGroup(17, 'iWrite', 'tclString')
  call CheckGroup(18, '0', '')
  call CheckGroup(18, 'iRead', 'pdlName')
  call CheckGroup(18, 'iReset', 'pdlCommand')
  " IEEE 7.7 permits at most two endpoints, including computed ones.
  for bounds in ['[expr 7]:0:0', '7:[expr 6]:0', '[expr 7]' . repeat(':0', 256),
        \ '[expr 7]:[expr 3]:0', '[expr 7]:[expr 3]' . repeat(':0', 256),
        \ '[expr [expr [expr 7]]]' . repeat(':0', 256)]
    call setline(17, 'iCall f reg\[' . bounds . '\] iRead; iReset')
    call CheckGroup(17, 'expr', 'tclCommand')
    call CheckGroup(17, '0', '')
    call CheckGroup(17, 'iRead', 'pdlName')
    call CheckGroup(17, 'iReset', 'pdlCommand')
  endfor
  " A ] inside a braced list is data. Only the command's own ] can
  " introduce a second endpoint or end the substitution.
  for close in [']', '\]']
    for value in ['[expr [expr [expr 7]]]', '[lindex {7 ]} 0]']
      call setline(17, 'iCall f reg\[' . value . ':0' . close . '\;iApply iRead; iReset')
      call CheckGroup(17, 'iCall', 'pdlCommand')
      call CheckGroup(17, '0' . close . '\;', '')
      call CheckGroup(17, 'iRead', 'pdlName')
      call CheckGroup(17, 'iReset', 'pdlCommand')
    endfor
    call setline(17, ['iCall f reg\[7:[lindex {2 ]:3} 0]' . close . '.pin iRead; iReset',
          \ 'iCall f reg\[[expr 7]:[expr 0]' . close . 'tail iRead; iReset'])
    call CheckGroup(17, '7:', 'tclNumber')
    call CheckGroup(17, 'pin', 'pdlName')
    call CheckGroup(18, 'tail', '')
    call CheckGroup(18, 'iRead', 'pdlName')
    call CheckGroup(18, 'iReset', 'pdlCommand')
    call setline(17, 'iCall f reg\[[expr 7]:0b$bit' . close . '.pin iRead; iReset')
    call CheckGroup(17, '0b', 'pdlNumber')
    call CheckGroup(17, '$bit', 'tclVarRef')
    call CheckGroup(17, 'pin', 'pdlName')
    for high in ['0xF', '0b101', '0B$hi']
      call setline(17, 'iCall f reg\[' . high . ':[expr 0]' . close . '\;iApply iRead; iReset')
      call CheckGroup(17, 'iCall', 'pdlCommand')
      call CheckGroup(17, high, '')
      if high ==# '0B$hi'
        call CheckGroup(17, '$hi', 'tclVarRef')
      endif
    endfor
    " A literal suffix belongs to the same argument, including digits
    " and punctuation. The radix before a Tcl command is also data.
    for suffix in ['-tail', '/x', '+1', ':foo', 'x-y', '123', '0xA', '\;iApply']
      call setline(17, ['iCall f reg\[7:0x[expr 0]' . close . suffix . ' iRead; iReset',
            \ 'iCall f reg\[7:0b[expr 0]' . close . '.pin iRead; iReset',
            \ 'iCall f reg\[[expr 7]:[expr 0]' . close . suffix . ' iRead; iReset'])
      call CheckGroup(17, '7:', '')
      call CheckGroup(17, '0x[', '')
      call CheckGroup(17, suffix, '')
      call CheckGroup(18, '0b[', 'pdlNumber')
      call CheckGroup(18, 'pin', 'pdlName')
      call CheckGroup(19, suffix, '')
      for row in [17, 18, 19]
        call CheckGroup(row, 'expr', 'tclCommand')
        call CheckGroup(row, 'iRead', 'pdlName')
        call CheckGroup(row, 'iReset', 'pdlCommand')
      endfor
    endfor
    " A suffix on a computed range still decides whether the leading
    " number belongs to a vector, even across a Tcl command boundary.
    " Include nonadjacent closes and apparent ]] delimiters in Tcl data.
    for lower in [repeat('[expr ', 32) . '0' . repeat(']', 32),
          \ repeat('[expr ', 32) . '0' . repeat(' + 0]', 32),
          \ repeat('[expr ', 11) . '0' . repeat(']', 10) . '+1]',
          \ repeat('[expr ', 12) . '0' . repeat('] / 1', 11) . ']',
          \ repeat('[expr ', 9) . '0' . repeat('] + $z', 8) . ']',
          \ repeat('[expr ', 10) . '0' . repeat(']<<1 & 0xF', 9) . ']',
          \ repeat('[expr ', 12) . '0' . repeat('] | (0 ^ 0b0)', 11) . ']',
          \ repeat('[expr ', 12) . '0' . repeat('] + [lindex {0 1} 0]', 11) . ']',
          \ repeat('[expr ', 9) . '0' . repeat('] + [expr [expr 0]]', 8) . ']',
          \ repeat('[expr ', 12) . '0' . repeat(']', 11) . '+[lindex {0 ]]:a} 0]]',
          \ repeat('[expr ', 12) . '0' . repeat(']', 11) . '+int($z)]',
          \ repeat('[expr ', 9) . '0' . repeat(']', 8) . '+[expr [expr [expr [expr 0]]]]]',
          \ repeat('[expr ', 9) . '0' . repeat(']', 8) . '+[expr {0}]; expr 0]',
          \ repeat('[expr ', 9) . '0' . repeat(']', 8) . ' eq 1]',
          \ repeat('[expr ', 9) . '0' . repeat(']', 8) . ' ne 0]',
          \ repeat('[expr ', 9) . '0' . repeat(']', 8) . ' in {{1 2}}]',
          \ repeat('[expr ', 9) . '0' . repeat(']', 8) . ' ni {{0 1}}]',
          \ repeat('[expr ', 9) . '0' . repeat(']', 8) . ' ? true : 0]',
          \ repeat('[expr ', 9) . '0' . repeat(']', 8) . '; expr 0]',
          \ repeat('[expr ', 9) . '0' . repeat(']', 8) . ' + ' . repeat('[expr ', 9) . '0' . repeat(']', 10),
          \ '[expr ' . repeat('[lindex ', 15) . '0' . repeat(' 0]', 15) . ']',
          \ "[expr 1\nexpr [expr [expr 0]]+1]",
          \ '[' . repeat("expr 1\n", 16) . 'expr 0]',
          \ "[expr 1\nlindex {0 ]]:a} 0]", "[expr 1\nlindex \"0 ]]:a\" 0]",
          \ "[expr 1\nlindex {0 \\} ]]:a} 0]", "[expr 1\nlindex {0 {a} ]]:a} 0]",
          \ "[expr 1\nlindex \"0 a\\\" ]]:a\" 0]", "[expr 1\nlindex \"0 a\\\" data\" 0]",
          \ "[expr 1\nlindex {0\n ]]:a} 0]", "[expr 1\nlindex \"0\n ]]:a\" 0]",
          \ "[expr {\n  [lindex {0 ]} 0]\n}]", "[expr {\n  [lindex {0 ]]:a} 0]\n}]",
          \ "[expr 1\nlindex {0 ]]:a} 0\nexpr 0]", "[expr 1\nexpr 0\n# ]]:x\n]",
          \ "[expr 1\nexpr [expr [expr 0]] + 0]", "[expr [expr [expr 0]]\nexpr 0]",
          \ '[expr 1; lindex {0 {{{]]:a}}}} 0]', '[expr 1; lindex {0 \} ]]:a} 0]',
          \ '[expr [lindex [list [expr 0]] 0]]', "[expr \\\n  0]",
          \ "[expr \\\r\n  0]", "[expr {\n  0\n}]", "[expr 1\nexpr 0]"]
      for suffix in ['\;iApply', '.pin', '::pin']
        let lines = split('iCall f reg\[7:' . lower . close . suffix . ' iRead; iReset', "\n")
        call setline(17, lines)
        syntax sync fromstart
        let last = 16 + len(lines)
        let literal = suffix ==# '\;iApply'
        call CheckGroup(17, '7:', literal ? '' : 'tclNumber')
        call CheckGroup(17, 'expr', 'tclCommand')
        call CheckGroup(last, literal ? 'iApply' : 'pin', literal ? '' : 'pdlName')
        call CheckGroup(last, 'iRead', 'pdlName')
        call CheckGroup(last, 'iReset', 'pdlCommand')
      endfor
    endfor
  endfor
  " Brackets in a later command or independent operand cannot change a
  " completed index, even if the later text begins with a digit or sign.
  let deep = 'iCall f reg\[7:' . repeat('[expr ', 9) . '0' . repeat(']', 9)
  for close in [']', '\]']
    for rest in ['; puts a]]tail', ' 0 foo]]tail', ' -option foo]]tail', ' -foo; # ]]tail',
          \ ' +1]]tail', ' -1]]tail', ' + [expr 0]]tail', ' in {{1 2}} ]]tail']
      call setline(17, deep . close . rest)
      call CheckGroup(17, '7:', 'tclNumber')
    endfor
    call setline(17, deep . close . '+1; puts foo]]')
    call CheckGroup(17, '7:', '')
  endfor
  unlet deep
  " Only a substitution owns the ] after a name. In a bare word the
  " following argument still belongs to iCall.
  for src in ['iCall f foo]]tail iRead; iReset', 'if {1} {iCall f foo] iRead; iReset}',
        \ 'iCall f foo].pin iRead; iReset', 'iCall f foo}tail iRead; iReset',
        \ 'if {1} {iCall f foo]::pin iRead}; iReset',
        \ 'iCall f foo[expr 0]]tail iRead; iReset',
        \ 'set x [iCall f foo}tail iRead]; iReset',
        \ 'set x "[iCall f foo[expr 0]}tail iRead]"; iReset']
    call setline(17, src)
    call CheckGroup(17, 'foo', 'pdlName')
    call CheckGroup(17, 'iRead', 'pdlName')
    call CheckGroup(17, 'iReset', 'pdlCommand')
  endfor
  for word in [']', '}', ']tail', '}tail']
    call setline(17, 'iCall f ' . word . ' iRead; iReset')
    call CheckGroup(17, 'iRead', 'pdlName')
    call CheckGroup(17, 'iReset', 'pdlCommand')
  endfor
  " Punctuation can continue a name, including a path after a vector.
  for word in ['foo].foo-bar', 'foo]::foo-bar', 'foo-bar', 'block-1', 'name=value',
        \ 'data/input.dat', 'reg[7:0].foo-bar', 'reg\[7:0].foo-bar', 'foo+bar']
    call setline(17, 'iCall f ' . word . ' iRead; iReset')
    call CheckGroup(17, 'iRead', 'pdlName')
    call CheckGroup(17, 'iReset', 'pdlCommand')
  endfor
  call setline(17, 'set x "[iCall f foo-bar iRead]tail"; iReset')
  syntax sync fromstart
  call CheckGroup(17, 'set', 'tclCommand')
  call CheckGroup(17, 'iRead', 'pdlName')
  call CheckGroup(17, 'tail', 'tclString')
  call CheckGroup(17, 'iReset', 'pdlCommand')
  " IEEE 7.6(k) and 7.9.8. Option-like words are procedure arguments.
  for arg in ['-opt', '+opt', '-', '--', '-x-y', '-opt value', '-opt -other',
        \ '-opt $value', '-opt {two words}', '-opt "two words"', '-tag=[expr 0]',
        \ '-after RESET:IDLE', '-ignore_when_value_already_present auto',
        \ '-1.', '-1.x', '-0.5x', '-1:2', '2:3', '.hidden', '..',
        \ '-opt _test', '-opt ::x', '-opt (test)', '(3)', '_']
    call setline(17, 'iCall f ' . arg . ' iRead; iReset')
    call CheckGroup(17, 'iCall', 'pdlCommand')
    call CheckGroup(17, 'iRead', 'pdlName')
    call CheckGroup(17, 'iReset', 'pdlCommand')
  endfor
  for [arg, token, group] in [['-opt -42', '42', 'tclNumber'], ['+0xA', '0xA', 'pdlNumber'],
        \ ['-opt -.5', '.5', 'tclNumber'], ['+.5e-2', '.5e-2', 'tclNumber'],
        \ ['.25', '.25', 'tclNumber'], ['-0.75', '0.75', 'tclNumber'],
        \ ['-sync', '-sync', 'pdlOption'], ['-iPrefix', '-iPrefix', ''], ['-sync]tail', '-sync', ''],
        \ ['-opt [get_icl_scope -iCall]', '-iCall', 'pdlOption']]
    call setline(17, 'iCall f ' . arg . ' iRead; iReset')
    call CheckGroup(17, 'iCall', 'pdlCommand')
    call CheckGroup(17, token, group)
    call CheckGroup(17, 'iRead', 'pdlName')
  endfor
  call setline(17, 'if {1} {iCall f -{a b} iMerge}; iReset')
  call CheckGroup(17, 'iCall', 'pdlCommand')
  call CheckGroup(17, 'iMerge', 'pdlName')
  call CheckGroup(17, 'iReset', 'pdlCommand')
  " IEEE 7.6(k), 7.9.8 and 8.2. Only an initial brace groups a Tcl word.
  for arg in ['foo{a $x}', '-{a $x}', 'foo{a $x}.pin', 'foo{a b{c $x}d}',
        \ 'foo{a b\ $x}', 'foo"a $x"', 'foo{a $x/c}', '-{a ${x}}']
    call setline(17, 'if {1} {iCall f ' . arg . ' iRead}; iReset')
    call CheckGroup(17, 'iCall', 'pdlCommand')
    call CheckGroup(17, '$', 'tclVarRef')
    call CheckGroup(17, 'iRead', 'pdlName')
    call CheckGroup(17, 'iReset', 'pdlCommand')
  endfor
  for arg in ['foo{a [iGetReadData reg -hex]}', '-{a [iGetReadData reg -hex]}',
        \ 'foo{a [iGetReadData reg -hex]', 'foo"a [iGetReadData reg -hex]"']
    call setline(17, 'set x "[iCall f ' . arg . ' iRead]tail"; iReset')
    call CheckGroup(17, 'set', 'tclCommand')
    call CheckGroup(17, 'iGetReadData', 'pdlCommand')
    call CheckGroup(17, '-hex', 'pdlOption')
    call CheckGroup(17, 'iRead', 'pdlName')
    call CheckGroup(17, 'tail', 'tclString')
    call CheckGroup(17, 'iReset', 'pdlCommand')
  endfor
  for arg in ['foo{a', 'foo"a', 'foo{a b', 'foo"a b']
    call setline(17, 'iCall f ' . arg . '; iApply; iReset')
    call CheckGroup(17, 'iCall', 'pdlCommand')
    call CheckGroup(17, 'iApply', 'pdlCommand')
    call CheckGroup(17, 'iReset', 'pdlCommand')
  endfor
  call setline(17, ['if {1} {iCall f -{a \', '  $x {iApply $literal} b} iRead}; iReset'])
  syntax sync fromstart
  call CheckGroup(17, 'iCall', 'pdlCommand')
  call CheckGroup(17, '\', 'tclLineContinue')
  call CheckGroup(18, '$x', 'tclVarRef')
  call CheckGroup(18, '$literal', 'pdlMessage')
  call CheckGroup(18, 'iRead', 'pdlName')
  call CheckGroup(18, 'iReset', 'pdlCommand')
  " Inside a literal brace pair, a new word can still be grouped.
  for prefix in ['', '$v ', '[expr 0] ', '{*}']
    for [arg, group] in [['{$x [iApply]}', 'pdlMessage'], ['"a; iApply"', 'tclString']]
      call setline(17, 'if {1} {iCall f foo{ ' . prefix . arg . ' b} iRead}; iReset')
      syntax sync fromstart
      call CheckGroup(17, 'iCall', 'pdlCommand')
      call CheckGroup(17, 'iApply', group)
      call CheckGroup(17, 'iRead', 'pdlName')
      call CheckGroup(17, 'iReset', 'pdlCommand')
    endfor
  endfor
  " An outer script balances literal braces even across command boundaries.
  for sep in ['; ', "\n"]
    let lines = split('if {1} {iCall f foo{a ' . sep . 'iCall g b} iRead}; iReset', "\n")
    call setline(17, lines)
    syntax sync fromstart
    call CheckGroup(17, 'iCall', 'pdlCommand')
    call CheckGroup(16 + len(lines), 'iCall g', 'pdlCommand')
    call CheckGroup(16 + len(lines), 'iRead', 'pdlName')
    call CheckGroup(16 + len(lines), 'iReset', 'pdlCommand')
  endfor
  " Plain argument runs can end before an index, substitution or command.
  let saved_col = &l:synmaxcol
  setlocal synmaxcol=0
  for count_args in [2, 3, 127, 128, 129, 4096]
    call setline(17, 'iCall f -opt ' . repeat('arg ', count_args)
          \ . 'iRead reg[7:0] [expr 0] iWrite; iReset')
    call CheckGroup(17, 'iCall', 'pdlCommand')
    call CheckGroup(17, 'iRead', 'pdlName')
    call CheckGroup(17, '7:', 'tclNumber')
    call CheckGroup(17, 'expr', 'tclCommand')
    call CheckGroup(17, 'iWrite', 'pdlName')
    call CheckGroup(17, 'iReset', 'pdlCommand')
  endfor
  let &l:synmaxcol = saved_col
  call setline(17, ['set x "[iCall f -opt iRead]tail"; iReset',
        \ 'if {1} {iCall f -after \', '  iWrite}; iApply'])
  syntax sync fromstart
  call CheckGroup(17, 'set', 'tclCommand')
  call CheckGroup(17, 'iRead', 'pdlName')
  call CheckGroup(17, 'tail', 'tclString')
  call CheckGroup(17, 'iReset', 'pdlCommand')
  call CheckGroup(18, '-after', 'pdlOption')
  call CheckGroup(18, '\', 'tclLineContinue')
  call CheckGroup(19, 'iWrite', 'pdlName')
  call CheckGroup(19, 'iApply', 'pdlCommand')
  for path in ['reg\[7:0].pin', 'reg\[[expr 7]:0]::pin', 'reg\[7:[expr 0]].pin']
    call setline(17, 'iCall f ' . path . ' iRead; iReset')
    call CheckGroup(17, 'pin', 'pdlName')
    call CheckGroup(17, 'iRead', 'pdlName')
    call CheckGroup(17, 'iReset', 'pdlCommand')
  endfor
  call setline(17, 'if {1} {iCall f foo]tail}; iRead reg 1')
  call CheckGroup(17, 'iRead', 'pdlCommand')
  call setline(17, 'set x [iCall f foo]; iRead reg 1')
  call CheckGroup(17, 'iRead', 'pdlCommand')
  " Beyond the balanced preview, the same sign can start a separate
  " argument or continue the expression before its outermost close.
  for depth in [64, 65, 72, 73, 129]
    let deep = 'iCall f reg\[7:' . repeat('[expr ', depth) . '0'
    for close in [']', '\]']
      " Closes in another word or command cannot balance this range,
      " even when their count is a multiple of the fallback block size.
      for rest in [' +1]]tail', ' +1]]]]]]]]tail', ' -1' . repeat(']', 16) . 'tail',
            \ ' +1 foo]]]]]]]]tail', ' 0 foo]]]]]]]]tail']
        call setline(17, deep . repeat(']', depth) . close . rest . ' iRead; iReset')
        call CheckGroup(17, '7:', 'tclNumber')
        call CheckGroup(17, 'iRead', 'pdlName')
      endfor
      call setline(17, deep . repeat(']', depth) . close . '; puts foo]]]]]]]]tail')
      call CheckGroup(17, '7:', 'tclNumber')
      for [remaining, op] in [[1, ' ? true : 0'], [1, ' + 1'], [depth - 1, '; expr 0'],
            \ [57, ' + ' . repeat('[expr ', 9) . '0' . repeat(']', 9)],
            \ [depth / 2, ' + [expr 0]'], [57, ' + [lindex {0 ]]:a} 0]'], [57, ' + "0"']]
        let bound = deep . repeat(']', depth - remaining) . op . repeat(']', remaining) . close
        call setline(17, [bound . 'tail iRead; iReset', bound . '.pin iRead; iReset'])
        call CheckGroup(17, '7:', '')
        call CheckGroup(18, '7:', 'tclNumber')
        call CheckGroup(18, 'pin', 'pdlName')
        call CheckGroup(18, 'iReset', 'pdlCommand')
      endfor
    endfor
  endfor
  unlet deep bound
  " A braced or quoted value can end the chain at any depth. A later
  " argument cannot contribute brackets to the range.
  for depth in [65, 129, 321, 512]
    for leaf in ['0', '{0}', '"0"', '[lindex {0 1} 0]']
      let deep = 'iCall f reg\[7:' . repeat('[expr ', depth) . leaf . repeat(']', depth) . ']'
      for closes in [8, 16]
        call setline(17, deep . ' +1' . repeat(']', closes) . 'tail iRead; iReset')
        call CheckGroup(17, '7:', 'tclNumber')
      endfor
      call setline(17, deep . 'tail iRead; iReset')
      call CheckGroup(17, '7:', '')
    endfor
  endfor
  unlet deep
  " The brace and bracket ending a surrounding script do not belong to
  " the list inside the lower bound.
  call setline(17, 'set r "[if {1} {iCall f reg\[7:[lindex {0 {{] :foo ]]:3}}} 0]]tail iRead}]"; iReset')
  syntax sync fromstart
  call CheckGroup(17, 'set', 'tclCommand')
  call CheckGroup(17, '7:', 'tclEmbeddedStatement')
  call CheckGroup(17, 'iRead', 'pdlName')
  call CheckGroup(17, 'iReset', 'pdlCommand')
  call setline(17, 'iScan reg\[0xF:0x[expr 0]\]tail 8 -si 0xA; iReset')
  call CheckGroup(17, '0xF', 'tclNumber')
  call CheckGroup(17, '0xA', 'pdlNumber')
  call CheckGroup(17, 'iReset', 'pdlCommand')
  call setline(17, 'iRead reg\[7:[expr 0]\]tail 1; iReset')
  call CheckGroup(17, '[expr', '')
  call CheckGroup(17, 'expr', 'tclCommand')
  call CheckGroup(17, 'iReset', 'pdlCommand')
  " A literal [ inside list data cannot pair with the index close and
  " let a later command change this complete vector's highlighting.
  call setline(17, ['iCall f reg\[7:[expr [lindex {0 [} 0]]].pin iRead; iReset',
        \ 'iCall f reg\[7:[expr 0]]tail iRead; iReset'])
  syntax sync fromstart
  call CheckGroup(17, '7:', 'tclNumber')
  call CheckGroup(17, 'pin', 'pdlName')
  call CheckGroup(18, '7:', '')
  call setline(17, ['iProc f {} { iCall f reg\[7:[lindex {0 {{] :foo ]]:3}}} 0]].pin iRead; }; iReset',
        \ 'iProc g {} { iCall f reg\[7:[lindex {0 {{{] :foo ]]:3}}}} 0]]tail iRead; }; iReset'])
  syntax sync fromstart
  call CheckGroup(17, '7:', 'tclNumber')
  call CheckGroup(17, 'pin', 'pdlName')
  call CheckGroup(18, '7:', '')
  call setline(17, ['iCall f reg([expr 7]:0).pin iRead; iReset',
        \ 'iCall f reg([expr 7]' . repeat(':0', 256) . ') iRead; iReset',
        \ 'iCall f reg([expr 7]:[expr 3]:0) iRead; iReset'])
  call CheckGroup(17, '0)', 'tclNumber')
  call CheckGroup(17, 'pin', 'pdlName')
  for row in [18, 19]
    call CheckGroup(row, '0)', '')
    call CheckGroup(row, 'iRead', 'pdlName')
    call CheckGroup(row, 'iReset', 'pdlCommand')
  endfor
  for target in ['reg', '$reg', '[list reg]', 'reg[3]']
    let part = 'iCall f ' . target
    call setline(17, [part . ' \[7:0\] iRead; iReset',
          \ part . "\t" . '\[[iGetStatus]:0\] iRead; iReset'])
    call CheckGroup(17, '7:0', '')
    call CheckGroup(18, 'iGetStatus', 'pdlCommand')
    for row in [17, 18]
      call CheckGroup(row, '0\]', '')
      call CheckGroup(row, 'iRead', 'pdlName')
      call CheckGroup(row, 'iReset', 'pdlCommand')
    endfor
  endfor
  " Leave leading whitespace for Tcl's opening quote after escape pairs.
  for ending in ['', "\r"]
    call setline(19, ['iCall f a' . repeat('\', 3) . ending,
          \ '  "iRead; iReset" iWrite; iApply', 'iGetStatus'])
    syntax sync fromstart
    call CheckGroup(20, 'iRead', 'tclString')
    call CheckGroup(20, 'iReset', 'tclString')
    call CheckGroup(20, 'iWrite', 'pdlName')
    call CheckGroup(20, 'iApply', 'pdlCommand')
    call CheckGroup(21, 'iGetStatus', 'pdlCommand')
  endfor
  execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/decimal-' . mode . '.pdl')
  " Tcl word separators and whitespace inside an iScan vector differ.
  for gap in [" ", "\t", "\r", "\x0b", "\x0c"]
    let numeric = gap !=# "\x0b" && gap !=# "\x0c"
    call setline(1, ['iScan t 8 -si {' . gap . '0xAB} -so "0b' . gap . '10" -stable',
          \ 'set r [iScan t 8 -si {0xA' . gap . 'B} -so "0b10' . gap . '"]; iApply',
          \ 'iScan t 8 -si {1' . gap . '2} -so' . gap . '{0xF}'])
    for row in [1, 2]
      call CheckGroup(row, '{', numeric ? 'pdlNumber' : '')
      call CheckGroup(row, '0b', mode && numeric ? 'pdlNumber' : 'tclString')
    endfor
    call CheckGroup(1, '-stable', 'pdlOption')
    call CheckGroup(2, 'iApply', 'pdlCommand')
    call CheckGroup(3, '{1', numeric ? 'pdlNumber' : '')
    call CheckGroup(3, '{0xF}', 'pdlNumber')
  endfor
  " A closed nonnumeric field must not end the command before -so.
  call setline(1, ['iScan t 8 -si {0 b1010} -so {0xA B}; iApply',
        \ 'set v [iScan t 8 -si {bad} -so {0b1 X}]; iReset'])
  call CheckGroup(1, '0 b1010', '')
  call CheckGroup(1, '{0xA B}', 'pdlNumber')
  call CheckGroup(1, 'iApply', 'pdlCommand')
  call CheckGroup(2, '{0b1 X}', 'pdlNumber')
  call CheckGroup(2, 'iReset', 'pdlCommand')
  for gap in ["\x0b", "\x0c"]
    call setline(1, ['iScan t 8 -si {0b' . gap . '10', '11} -so {0xA B}; iApply',
          \ 'set v [iScan t 8 -si {' . gap . '0xA\', 'B} -so {0b10 X}]; iReset',
          \ 'iScan t 8 -si "0b' . gap . '10', 'iApply', 'iReset'])
    syntax sync fromstart
    call CheckGroup(1, '{0b', '')
    call CheckGroup(2, '{0xA B}', 'pdlNumber')
    call CheckGroup(4, '{0b10 X}', 'pdlNumber')
    call CheckGroup(4, 'iReset', 'pdlCommand')
    call CheckGroup(6, 'iApply', 'pdlCommand')
    call CheckGroup(7, 'iReset', 'pdlCommand')
  endfor
  " Tessent also permits decimal data split inside a single scan argument.
  call setline(1, ['iScan t 16 -si {12 34} -so "56 78" -stable',
        \ 'iScan t 16 -so { 09', '  87 } -si \', '  "12 \', '  34"; iApply',
        \ 'iScan t 16 -si {12 3x} -so "1 $bits"', 'iNote "12 34"',
        \ 'iScan t 16 -so {12', 'iReset'])
  syntax sync fromstart
  call CheckGroup(1, '34}', 'pdlNumber')
  call CheckGroup(1, '78', mode ? 'pdlNumber' : 'tclString')
  call CheckGroup(1, '-stable', 'pdlOption')
  call CheckGroup(3, '87', 'pdlNumber')
  call CheckGroup(5, '34', mode ? 'pdlNumber' : 'tclString')
  call CheckGroup(5, 'iApply', 'pdlCommand')
  call CheckGroup(6, '{12', '')
  call CheckGroup(6, '$bits', 'tclVarRef')
  call CheckGroup(7, '12', 'tclString')
  call CheckGroup(9, 'iReset', 'pdlCommand')
  call setline(10, 'iProc f {{x "12 34"} {y {45 67}} {z 0xAA}} {iApply}')
  call CheckGroup(10, '12 34', 'pdlQuotedDefault')
  call CheckGroup(10, '45 67', 'pdlMessage')
  call CheckGroup(10, '0xAA', 'pdlNumber')
  call setline(11, ['iScan t 16 -si {12 34}foo -so "56 78"$a',
        \ 'set x [list -si {12 34}]', 'set y [list item -so {12 34}]; iApply'])
  call CheckGroup(11, '{12', '')
  call CheckGroup(11, '56', 'tclString')
  call CheckGroup(12, '12', 'pdlMessage')
  call CheckGroup(13, '34', 'pdlMessage')
  call CheckGroup(13, 'iApply', 'pdlCommand')
  call setline(14, ['set s [dict create -si {12 34}]', 'lappend items -so {12 34}',
        \ 'iScan t 8 -si {12 34}; lappend items -so "56 78"',
        \ 'set v [iScan iRead 8 -so {12 34}]; iReset',
        \ 'iScan \', ' iWrite 8 \', ' -si {12 34} -so {56 78}; iApply',
        \ 'iScan t 8 -si [dict get $x -so {12 34}] -so {56 78}'])
  for line in [14, 15, 21]
    let col = stridx(getline(line), '{12') + 1
    call assert_true(col > 0)
    call assert_notequal('pdlNumber', synIDattr(synID(line, col, 1), 'name'), getline(line))
  endfor
  call CheckGroup(16, '{12', 'pdlNumber')
  call CheckGroup(16, '56', 'tclString')
  call CheckGroup(17, 'iRead', 'pdlName')
  call CheckGroup(17, '{12', 'pdlNumber')
  call CheckGroup(17, 'iReset', 'pdlCommand')
  call CheckGroup(19, 'iWrite', 'pdlName')
  call CheckGroup(20, '{12', 'pdlNumber')
  call CheckGroup(20, '{56', 'pdlNumber')
  call CheckGroup(20, 'iApply', 'pdlCommand')
  call CheckGroup(21, '{56', 'pdlNumber')
  " Keep the Tcl argument expansion in S02-7-9-12c-ok literal.
  call setline(22, ['iScan {*}{s 1 -so 0b01}', 'iScan {iRead} 8 -si {12 34}', 'iApply'])
  call CheckGroup(22, '-so', 'pdlMessage')
  call CheckGroup(22, '0b01', 'pdlMessage')
  call CheckGroup(23, 'iRead', 'pdlMessage')
  call CheckGroup(23, '{12', 'pdlNumber')
  call CheckGroup(24, 'iApply', 'pdlCommand')
  " A Tcl list expansion can supply scan data or the remaining options.
  call setline(25, ['iScan t 8 -si {*}{0xFF} -so {0xA B} -stable; iApply',
        \ 'set v [iScan t 8 -si \', '  {*}{{0b10 01}} -so {0b1 X}]; iReset',
        \ 'iScan t 8 -si 0xFF {*}{-so {0xA B} -stable}; iApply',
        \ 'iScan t 8 -si 0xFF {*}$flags -so {0xA B}; iApply',
        \ 'iScan t 8 -si {*}"$bits" -so {0xA B}; iApply'])
  call CheckGroup(25, '0xFF', 'pdlMessage')
  call CheckGroup(25, '-stable', 'pdlOption')
  call CheckGroup(27, '0b10', 'pdlMessage')
  call CheckGroup(27, '{0b1 X}', 'pdlNumber')
  call CheckGroup(27, 'iReset', 'pdlCommand')
  call CheckGroup(28, '-so', 'pdlMessage')
  call CheckGroup(28, '0xA', 'pdlMessage')
  call CheckGroup(28, 'iApply', 'pdlCommand')
  call CheckGroup(29, '$flags', 'tclVarRef')
  call CheckGroup(30, '$bits', 'tclVarRef')
  for row in [25, 29, 30]
    call CheckGroup(row, '{0xA B}', 'pdlNumber')
    call CheckGroup(row, 'iApply', 'pdlCommand')
  endfor
  " An escaped separator leaves the brace inside a bare Tcl word.
  for count_slashes in range(1, 4)
    let part = 'iScan t 8 -si x' . repeat('\', count_slashes) . ' '
    if count_slashes % 2
      call setline(31, [part . '{ -so {0xA B}; iApply',
            \ part . '{*}{iRead; iReset', 'iWrite r 0xFF', 'iApply'])
      call CheckGroup(31, '{0xA B}', 'pdlNumber')
      call CheckGroup(32, 'iReset', 'pdlCommand')
      call CheckGroup(33, 'iWrite', 'pdlCommand')
      call CheckGroup(34, 'iApply', 'pdlCommand')
    else
      call setline(31, part . '{*}{-so {0xA B}}; iApply')
      call CheckGroup(31, '-so', 'pdlMessage')
      call CheckGroup(31, 'iApply', 'pdlCommand')
    endif
  endfor
  execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/mixed-' . mode . '.pdl')
  let mixed = ['iCall \', ' iRead iApply', 'iWrite r \', ' iReset',
        \ 'iNote -status\', ' {iCall}', 'iScan t 4 -si {0b11', ' 00} -so \',
        \ ' "0xA\', ' F" -stable', 'iProc \', 'iApply \', '{iRead} \',
        \ '{ # iWrite', ' iReset', '}', '# first \', ' iApply',
        \ '# second \\', ' iReset', 'iWrite \', '  ', 'iApply',
        \ 'iPrefix \', '-', 'iCall [get_icl_scope \', ' -icall].iRead iWrite',
        \ 'set v \', ' {iCall}', 'puts \', ' {iRead}', 'if \', ' {$ok} { # iApply', '}',
        \ 'iProc run {{arg \', '  {iWrite}}} {# "iRead', ' iApply', '}']
  call setline(1, map(mixed, 'v:val . "\r"') + ['iReset'])
  call CheckGroup(1, '\', 'tclLineContinue')
  call CheckGroup(2, 'iRead', 'pdlProcedure')
  call CheckGroup(2, 'iApply', 'pdlName')
  call CheckGroup(4, 'iReset', 'pdlName')
  call CheckGroup(5, '-status', 'pdlOption')
  call CheckGroup(6, 'iCall', 'pdlMessage')
  call CheckGroup(8, '00', 'pdlNumber')
  call CheckGroup(10, 'F"', mode ? 'pdlNumber' : 'tclString')
  call CheckGroup(10, '-stable', 'pdlOption')
  call CheckGroup(12, 'iApply', 'pdlProcedure')
  call CheckGroup(13, 'iRead', 'pdlName')
  call CheckGroup(14, 'iWrite', 'tclComment')
  call CheckGroup(15, 'iReset', 'pdlCommand')
  call CheckGroup(18, 'iApply', 'tclComment')
  call CheckGroup(20, 'iReset', 'pdlCommand')
  call CheckGroup(23, 'iApply', 'pdlCommand')
  call CheckGroup(25, '-', 'pdlPrefixReset')
  call CheckGroup(27, '-icall', 'pdlOption')
  call CheckGroup(27, 'iRead', 'pdlProcedure')
  call CheckGroup(27, 'iWrite', 'pdlName')
  call CheckGroup(29, 'iCall', 'pdlMessage')
  call CheckGroup(31, 'iRead', 'pdlMessage')
  call CheckGroup(33, 'iApply', 'tclComment')
  call CheckGroup(35, '\', 'tclLineContinue')
  call CheckGroup(36, 'iWrite', 'pdlMessage')
  call CheckGroup(36, 'iRead', 'tclComment')
  call CheckGroup(37, 'iApply', 'pdlCommand')
  call CheckGroup(39, 'iReset', 'pdlCommand')
endfor
unlet g:icl_pdl_modern_syntax_groups

" Continuations can also split a command substitution inside a PDL word.
for ending in ['', "\r"]
  execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/query-' . len(ending) . '.pdl')
  let query = ['iCall [\', ' get_icl_scope -iCall].iRead iApply',
        \ 'iCall run [\', ' iGetReadData r -hex] iRead',
        \ 'iWrite r 0x[\', ' format %X $v]', 'iScan p 4 -si 0b[\',
        \ ' dict get $u x] -stable', 'iProc [dict \',
        \ ' get $units mode]_run {iRead} {# "iWrite', ' iApply', '}',
        \ 'iProc [', ' dict get $units mode', ']_next {} {# "iRead', ' iWrite r 1', '}']
  call setline(1, map(query, 'v:val . ending') + ['iReset'])
  call CheckGroup(2, 'get_icl_scope', 'tclCommand')
  call CheckGroup(2, 'iRead', 'pdlProcedure')
  call CheckGroup(2, 'iApply', 'pdlName')
  call CheckGroup(4, 'iGetReadData', 'pdlCommand')
  call CheckGroup(4, 'iRead', 'pdlName')
  call CheckGroup(5, '0x', 'pdlNumber')
  call CheckGroup(6, 'format', 'tclCommand')
  call CheckGroup(7, '0b', 'pdlNumber')
  call CheckGroup(8, '-stable', 'pdlOption')
  call CheckGroup(10, '_run', 'pdlProcedure')
  call CheckGroup(10, 'iRead', 'pdlName')
  call CheckGroup(10, 'iWrite', 'tclComment')
  call CheckGroup(11, 'iApply', 'pdlCommand')
  call CheckGroup(15, '_next', 'pdlProcedure')
  call CheckGroup(15, 'iRead', 'tclComment')
  call CheckGroup(16, 'iWrite', 'pdlCommand')
  call CheckGroup(18, 'iReset', 'pdlCommand')
endfor

" A continuation escapes one newline. Spaces or tabs don't escape another.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/blank-lines.pdl')
call setline(1, ['iCall foo \', '  ', 'iApply', 'iCall \', "\t", 'iRead r',
      \ 'iGoToTapState \', '  ', 'IDLE', 'iScan tap 4 -si \', "\t", '{0b00 01}',
      \ 'iWrite \', '', 'iReset'])
call CheckGroup(1, '\', 'tclLineContinue')
call CheckGroup(3, 'iApply', 'pdlCommand')
call CheckGroup(6, 'iRead', 'pdlCommand')
call CheckGroup(9, 'IDLE', '')
call assert_notequal('pdlNumber', synIDattr(synID(12, 1, 1), 'name'))
call CheckGroup(15, 'iReset', 'pdlCommand')
call setline(1, ['iCall ns::foo iReset child.iWrite; iApply', 'iCall foo $arg',
      \ 'iCall foo "iReset"', 'iProc foo {} { iReset }'])
call CheckGroup(1, 'iReset', 'pdlName')
call CheckGroup(1, 'iWrite', 'pdlName')
call CheckGroup(1, 'iApply', 'pdlCommand')
call CheckGroup(2, '$arg', 'tclVarRef')
call CheckGroup(3, 'iReset', 'tclString')
call CheckGroup(4, 'iReset', 'pdlCommand')

" IEEE 7.9.5 and 7.9.8. Names stay names after other argument types.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/arguments.pdl')
call setline(1, ['iCall foo 10 iReset 0xFF iWrite 0b01 iRead; iApply',
      \ 'iCall foo $arg iClock', 'iWrite $reg iCall', 'iCall foo 0b1 \',
      \ '  iMerge', 'iWrite r 1', 'iReset', 'iCall foo 1 "iApply"',
      \ 'iProc run {iWrite {iRead 0xAF} {iClock iMerge}} { iApply }',
      \ 'iTopProc top {iReset} { iWrite t 0b1 }',
      \ 'iProc setup {first', '  {iRead 42}} {', '  iReset', '}',
      \ 'iCall foo $x [iGetStatus]'])
call CheckGroup(1, '10', 'tclNumber')
call CheckGroup(1, 'iReset', 'pdlName')
call CheckGroup(1, '0xFF', 'pdlNumber')
call CheckGroup(1, 'iWrite', 'pdlName')
call CheckGroup(1, '0b01', 'pdlNumber')
call CheckGroup(1, 'iRead', 'pdlName')
call CheckGroup(1, 'iApply', 'pdlCommand')
call CheckGroup(2, '$arg', 'tclVarRef')
call CheckGroup(2, 'iClock', 'pdlName')
call CheckGroup(3, 'iCall', 'pdlName')
call CheckGroup(5, 'iMerge', 'pdlName')
call CheckGroup(7, 'iReset', 'pdlCommand')
call CheckGroup(8, 'iApply', 'tclString')
call CheckGroup(9, 'iWrite', 'pdlName')
call CheckGroup(9, 'iRead', 'pdlName')
call CheckGroup(9, '0xAF', 'pdlNumber')
call CheckGroup(9, 'iMerge', 'pdlName')
call CheckGroup(9, 'iApply', 'pdlCommand')
call CheckGroup(10, 'iReset', 'pdlName')
call CheckGroup(10, 'iWrite', 'pdlCommand')
call CheckGroup(12, 'iRead', 'pdlName')
call CheckGroup(12, '42', 'tclNumber')
call CheckGroup(13, 'iReset', 'pdlCommand')
call CheckGroup(15, 'iGetStatus', 'pdlCommand')
call setline(1, ['iProc config \', '  {iReset {iRead 0b11}} \', '  { iApply }',
      \ 'iCall action {first} {second}', 'iProc empty {} { iCall other }',
      \ 'iCall test 2 0x1 $arg iTake', 'iWrite $ns::target 0x1'])
call CheckGroup(1, '\', 'tclLineContinue')
call CheckGroup(2, 'iReset', 'pdlName')
call CheckGroup(2, 'iRead', 'pdlName')
call CheckGroup(2, '\', 'tclLineContinue')
call CheckGroup(3, 'iApply', 'pdlCommand')
call assert_notequal('pdlName', synIDattr(synID(4, 15, 1), 'name'))
call CheckGroup(5, 'iCall', 'pdlCommand')
call CheckGroup(6, 'iTake', 'pdlName')
call CheckGroup(7, 'target', 'tclVarRef')
" The Tessent argument list can give a formal a braced Tcl default.
" Quotes inside literal data or the opening comment must stay local.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/list-defaults.pdl')
call setline(1, ['iProc run {iRead {iApply {}}} {# "iWrite',
      \ '  iReset', '}', 'iTopProc top {{iCall {iApply # "}} {iRead 0xAF}} {# iNote',
      \ '  iWrite r 1', '}', 'iProc run {{iApply ${value}} {iRead "a b"}} {# iScan',
      \ '  iApply', '}', 'iProc run {iRead {iState \', '  {a b}}} \',
      \ '  {# iNote', '  iReset', '}', 'iProc original { iWrite r 1; iApply }'])
call CheckGroup(1, 'iRead', 'pdlName')
call CheckGroup(1, 'iApply', 'pdlName')
call CheckGroup(1, 'iWrite', 'tclComment')
call CheckGroup(2, 'iReset', 'pdlCommand')
call CheckGroup(4, 'iCall', 'pdlName')
call CheckGroup(4, 'iApply', 'pdlMessage')
call CheckGroup(4, 'iRead', 'pdlName')
call CheckGroup(4, '0xAF', 'pdlNumber')
call CheckGroup(4, 'iNote', 'tclComment')
call CheckGroup(5, 'iWrite', 'pdlCommand')
call CheckGroup(7, 'iApply', 'pdlName')
call CheckGroup(7, '${value}', 'tclVarRef')
call CheckGroup(7, 'a b', 'pdlQuotedDefault')
call CheckGroup(7, 'iScan', 'tclComment')
call CheckGroup(8, 'iApply', 'pdlCommand')
call CheckGroup(10, 'iState', 'pdlName')
call CheckGroup(10, '\', 'tclLineContinue')
call CheckGroup(11, 'a b', 'pdlMessage')
call CheckGroup(12, 'iNote', 'tclComment')
call CheckGroup(13, 'iReset', 'pdlCommand')
call CheckGroup(15, 'iWrite', 'pdlCommand')
call CheckGroup(15, 'iApply', 'pdlCommand')
call setline(16, ['iProc run {{arg "[iRead] $data"}} {# "iWrite', '  iReset', '}'])
call CheckGroup(16, 'iRead', 'pdlQuotedDefault')
call CheckGroup(16, '$data', 'pdlQuotedDefault')
call CheckGroup(16, 'iWrite', 'tclComment')
call CheckGroup(17, 'iReset', 'pdlCommand')
" A nested default can be much deeper than the formal list itself.
for depth in [3, 16, 64]
  execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/deep-list-' . depth . '.pdl')
  let nested = repeat('{item ', depth) . 'iWrite' . repeat('}', depth)
  call setline(1, ['iProc run {iRead {arg ' . nested . '}} {# "iNote',
        \ '  iApply', '}', 'iTopProc setup {{mode 1} {arg {',
        \ '  ' . nested, '}} {iReset 0x1}} \', '  {# "iWrite', '  iRead r', '}',
        \ 'iProc original { iCall sample {arg ' . nested . '} }',
        \ 'iProc original { iCall sample {a} {b}; iApply }'])
  call CheckGroup(8, 'iRead', 'pdlCommand')
  call CheckGroup(1, 'iRead', 'pdlName')
  call CheckGroup(1, 'iWrite', 'pdlMessage')
  call CheckGroup(1, 'iNote', 'tclComment')
  call CheckGroup(2, 'iApply', 'pdlCommand')
  call CheckGroup(4, 'mode', 'pdlName')
  call CheckGroup(5, 'iWrite', 'pdlMessage')
  call CheckGroup(6, 'iReset', 'pdlName')
  call CheckGroup(6, '0x1', 'pdlNumber')
  call CheckGroup(7, 'iWrite', 'tclComment')
  call CheckGroup(10, 'iCall', 'pdlCommand')
  call CheckGroup(10, 'sample', 'pdlProcedure')
  call CheckGroup(10, 'iWrite', 'pdlMessage')
  call CheckGroup(11, 'iCall', 'pdlCommand')
  call CheckGroup(11, 'iApply', 'pdlCommand')
endfor
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/multiline-defaults.pdl')
call setline(1, ['iProc run {{x {a {b}', '  iWrite}}} {# "iNote', '  iApply', '}',
      \ 'iProc run {arg {x {a {b}}}', '  {iRead 1}} {# "iNote', '  iApply', '}',
      \ 'iProc run {iRead {x {a {b} c', '  iWrite}}} {# "iNote', '  iApply', '}',
      \ 'iProc run {arg {x {outer {a {b}}', '  iWrite}}} {# "iNote', '  iApply', '}'])
for row in [1, 5, 9, 13]
  call CheckGroup(row, 'x', 'pdlName')
  call CheckGroup(row + 1, 'iNote', 'tclComment')
  call CheckGroup(row + 2, 'iApply', 'pdlCommand')
endfor
call CheckGroup(2, 'iWrite', 'pdlMessage')
call CheckGroup(6, 'iRead', 'pdlName')
call CheckGroup(10, 'iWrite', 'pdlMessage')
call CheckGroup(14, 'iWrite', 'pdlMessage')
call setline(17, ['iProc run {{arg {{{{iWrite}}}}', '  }} {# iRead', ' iApply', '}',
      \ 'iProc original {', '  iCall helper {value {iRead}}', '  iApply', '}'])
call CheckGroup(17, 'iWrite', 'pdlMessage')
call CheckGroup(18, 'iRead', 'tclComment')
call CheckGroup(22, 'iCall', 'pdlCommand')
call CheckGroup(22, 'helper', 'pdlProcedure')
call CheckGroup(23, 'iApply', 'pdlCommand')
call setline(25, ['iProc original {if {${ready}} { iApply }}',
      \ 'iProc original {iCall helper {a {b}} {c {d}}; iReset}'])
call CheckGroup(25, 'if', 'tclConditional')
call CheckGroup(25, 'iApply', 'pdlCommand')
call CheckGroup(26, 'helper', 'pdlProcedure')
call CheckGroup(26, 'iReset', 'pdlCommand')
call setline(27, ['iProc run {iRead {a {b}}', '  {c {d}}} {# "iWrite', '  iApply', '}',
      \ 'iProc original {if {${ok}} {', '  iApply', '}}'])
call CheckGroup(27, 'iRead', 'pdlName')
call CheckGroup(28, 'iWrite', 'tclComment')
call CheckGroup(29, 'iApply', 'pdlCommand')
call CheckGroup(31, 'if', 'tclConditional')
call CheckGroup(32, 'iApply', 'pdlCommand')
call setline(34, ['iProc run {{iWrite}} {# "iRead', '  iReset', '}'])
call CheckGroup(34, 'iWrite', 'pdlName')
call CheckGroup(34, 'iRead', 'tclComment')
call CheckGroup(35, 'iReset', 'pdlCommand')
for cmd in ['iProc', 'iTopProc']
  execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/pair-first-' . cmd . '.pdl')
  call setline(1, [cmd . ' run {{x {a {b {c}}', '  iWrite', '  }}} {# "iNote',
        \ '  iApply', '}', 'iReset', cmd . ' run {{x {a}}', '  args} {# "iNote',
        \ '  iApply', '}', 'iReset'])
  call CheckGroup(2, 'iWrite', 'pdlMessage')
  call CheckGroup(8, 'args', 'pdlName')
  for row in [3, 8]
    call CheckGroup(row, 'iNote', 'tclComment')
    call CheckGroup(row + 1, 'iApply', 'pdlCommand')
    call CheckGroup(row + 3, 'iReset', 'pdlCommand')
  endfor
endfor
call setline(12, ['iProc original { iCall helper {arg {iWrite}} 1; iApply }',
      \ 'iProc original { iCall helper {arg {iWrite}} {ok}; iApply }'])
for row in [12, 13]
  call CheckGroup(row, 'iCall', 'pdlCommand')
  call CheckGroup(row, 'helper', 'pdlProcedure')
  call CheckGroup(row, 'iWrite', 'pdlMessage')
  call CheckGroup(row, 'iApply', 'pdlCommand')
endfor
call setline(14, ['iProc setup {iReset {iRead "${var}"} {iWrite 0xFA}} {# "iCall',
      \ '  iApply', '}'])
call CheckGroup(14, 'iReset', 'pdlName')
call CheckGroup(14, '${var}', 'pdlQuotedDefault')
call CheckGroup(14, 'iCall', 'tclComment')
call CheckGroup(15, 'iApply', 'pdlCommand')
" Generated PDL combines Tcl substitutions with static path components.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/generated-paths.pdl')
call setline(1, ['iWrite ${bap_instance}.BIST_ASYNC_RESET_tdr 0b1',
      \ 'iRead [dict get $memory_instances m1].RA_STATUS_REG 0b0',
      \ 'iClock $lbist_inst.shift_clock_src',
      \ 'iWrite inner.${param}.iRead[3:0] iApply; iReset',
      \ 'iTake ${inst}.iCall', 'iRelease $units($index).iWrite',
      \ 'iRunLoop [expr $count+5] -sck ${controller_instance}.BIST_CLK',
      \ 'set data "[iGetReadData ${inst}.iRead -hex]"',
      \ 'iCall ${inst}.ns::iApply iWrite', 'iCall foo $params(key) iReset',
      \ 'iWrite $regi 0b$valuei', 'iScan tap 8 -si 0x${bits}',
      \ 'iNote "literal ${inst}.iWrite 0b$value"', '# $inst.iRead 0x$val',
      \ 'iWrite $reg [iGetReadData reg -hex]; iApply',
      \ 'iRead [dict get $units block].iCall iMerge; iApply'])
call CheckGroup(1, 'bap_instance', 'tclVarRef')
call CheckGroup(1, 'BIST_ASYNC_RESET_tdr', 'pdlName')
call CheckGroup(2, 'dict', 'tclCommand')
call CheckGroup(2, '$memory_instances', 'tclVarRef')
call CheckGroup(2, 'RA_STATUS_REG', 'pdlName')
call CheckGroup(3, 'shift_clock_src', 'pdlName')
call CheckGroup(4, 'inner', 'pdlName')
call CheckGroup(4, 'param', 'tclVarRef')
call CheckGroup(4, 'iRead', 'pdlName')
call CheckGroup(4, 'iApply', 'pdlName')
call CheckGroup(4, 'iReset', 'pdlCommand')
call CheckGroup(5, 'iCall', 'pdlName')
call CheckGroup(6, '$index', 'tclVarRef')
call CheckGroup(6, 'iWrite', 'pdlName')
call CheckGroup(7, 'BIST_CLK', 'pdlName')
call CheckGroup(8, 'iRead', 'pdlName')
call CheckGroup(8, '-hex', 'pdlOption')
call CheckGroup(9, 'iApply', 'pdlProcedure')
call CheckGroup(9, 'iWrite', 'pdlName')
call CheckGroup(10, 'iReset', 'pdlName')
call CheckGroup(11, '0b', 'pdlNumber')
call CheckGroup(11, '$valuei', 'tclVarRef')
call CheckGroup(12, '0x', 'pdlNumber')
call CheckGroup(12, 'bits', 'tclVarRef')
call CheckGroup(13, 'iWrite', 'tclString')
call CheckGroup(13, '0b', 'tclString')
call CheckGroup(14, '0x', 'tclComment')
call CheckGroup(15, 'iGetReadData', 'pdlCommand')
call CheckGroup(15, 'iApply', 'pdlCommand')
call CheckGroup(16, 'iCall', 'pdlName')
call CheckGroup(16, 'iMerge', 'pdlName')
call CheckGroup(16, 'iApply', 'pdlCommand')
call setline(1, ['iCall child.${inst}.ns::iWrite ${inst}.iRead; iApply',
      \ 'iCall run $params(${leaf}.iRead,seed) iWrite',
      \ 'iCall [dict get $units m1].iScan iApply',
      \ 'iWrite inner.${param} $PARAM($param)'])
call CheckGroup(1, 'child', 'pdlProcedure')
call CheckGroup(1, 'inst', 'tclVarRef')
call CheckGroup(1, 'iWrite', 'pdlProcedure')
call CheckGroup(1, 'iRead', 'pdlName')
call CheckGroup(1, 'iApply', 'pdlCommand')
call CheckGroup(2, 'leaf', 'tclVarRef')
call CheckGroup(2, 'iRead', '')
call CheckGroup(2, 'iWrite', 'pdlName')
call CheckGroup(3, 'dict', 'tclCommand')
call CheckGroup(3, 'iScan', 'pdlProcedure')
call CheckGroup(3, 'iApply', 'pdlName')
call CheckGroup(4, 'param', 'tclVarRef')
call CheckGroup(4, '$PARAM', 'tclVarRef')
call setline(1, ['iCall child.${vendor}::iRead iApply',
      \ 'iCall [dict get $units ns]::iRead iApply',
      \ 'iCall $units(ns)::iRead iApply',
      \ 'iCall inst_${id}.iRead iApply',
      \ 'iProcsForModule ${vendor}::iWrite',
      \ 'iCall $ns::iRead iWrite', 'iRead $ns::iCall iApply'])
for i in range(1, 4)
  call CheckGroup(i, 'iRead', 'pdlProcedure')
  call CheckGroup(i, 'iApply', 'pdlName')
endfor
call CheckGroup(1, 'vendor', 'tclVarRef')
call CheckGroup(4, 'id', 'tclVarRef')
call CheckGroup(5, 'iWrite', 'pdlName')
call CheckGroup(6, 'iRead', 'tclVarRef')
call CheckGroup(6, 'iWrite', 'pdlName')
call CheckGroup(7, 'iCall', 'tclVarRef')
call CheckGroup(7, 'iApply', 'pdlName')
call setline(1, ['iWrite $reg(7:0) 0x$value', 'iCall $units(3).iRead iApply',
      \ 'iRead $reg(0xF:0b1) iWrite'])
call CheckGroup(1, '7', 'tclNumber')
call CheckGroup(1, '0)', 'tclNumber')
call CheckGroup(1, '0x', 'pdlNumber')
call CheckGroup(2, '3', 'tclNumber')
call CheckGroup(2, 'iRead', 'pdlProcedure')
call CheckGroup(3, '0xF', 'pdlNumber')
call CheckGroup(3, '0b1', 'pdlNumber')
call CheckGroup(3, 'iWrite', 'pdlName')
" Generated Tcl substitutions can end in the middle of a PDL word.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/interpolated.pdl')
call setline(1, ['iRead [format %s [lindex {x ]} 0]', '].iWrite[7:0] iApply; iReset',
      \ 'iWrite [list unit][format %d $n].iRead iApply; iReset',
      \ 'iScan [list x].iScan 8 -si {0xA B}; iApply',
      \ 'iCall run [list x] [iGetReadData r -hex]; iApply',
      \ 'iWrite r 0x[[list format] %X $arg]',
      \ 'iScan x 8 -si 0b[$convert $arg] -so {0xFF}'])
call CheckGroup(1, 'lindex', 'tclCommand')
for row in [2, 3]
  call CheckGroup(row, row == 2 ? 'iWrite' : 'iRead', 'pdlName')
  call CheckGroup(row, 'iApply', 'pdlName')
  call CheckGroup(row, 'iReset', 'pdlCommand')
endfor
call CheckGroup(4, 'iScan 8', 'pdlName')
call CheckGroup(4, '0xA', 'pdlNumber')
call CheckGroup(4, 'iApply', 'pdlCommand')
call CheckGroup(5, 'iGetReadData', 'pdlCommand')
call CheckGroup(5, '-hex', 'pdlOption')
call CheckGroup(5, 'iApply', 'pdlCommand')
call CheckGroup(6, '0x', 'pdlNumber')
call CheckGroup(6, 'list', 'tclCommand')
call CheckGroup(7, '0b', 'pdlNumber')
call CheckGroup(7, '$convert', 'tclVarRef')
call CheckGroup(7, '-so', 'pdlOption')
call setline(1, ['iWrite ${inst}.${name}_misr_i.iRead 0b[dict get $addr row]',
      \ 'iWrite block${b}_sib_i.sib 0x[format %X $value]',
      \ 'iRead ${inst}2.iWrite iApply; iReset',
      \ 'iCall ${unit}_run.iCall iRead; iApply',
      \ 'iCall ${inst}Start iWrite', 'iCall ${ns}${key}.iRead iApply',
      \ 'iCall $units(key)3_done iRead', 'iCall [dict get $units ns]_v::iRead iWrite',
      \ 'iCall run 0B[expr {$n+1}] iRead', 'iScan tap 8 -si 0X[format %X $bits]',
      \ 'iNote "0b[dict get $addr row] ${inst}_sib.iRead"',
      \ '# 0x[format %X $arg] ${inst}_sib.iRead',
      \ 'iWrite $params(${arg}_i.iCall) iRead', 'iCall ${proc} 3 iApply',
      \ 'iCall $ns::iRead iWrite', 'iApply',
      \ 'iScan tap 8 -si [dict get $v bits] -so 0b[dict get $v mask]; iApply'])
call CheckGroup(1, 'name', 'tclVarRef')
call CheckGroup(1, '_misr', 'pdlName')
call CheckGroup(1, 'iRead', 'pdlName')
call CheckGroup(1, '0b', 'pdlNumber')
call CheckGroup(1, 'dict', 'tclCommand')
call CheckGroup(1, '$addr', 'tclVarRef')
call CheckGroup(2, 'block', 'pdlName')
call CheckGroup(2, '_sib', 'pdlName')
call CheckGroup(2, 'sib 0x', 'pdlName')
call CheckGroup(2, '0x', 'pdlNumber')
call CheckGroup(2, 'format', 'tclCommand')
call CheckGroup(3, '2.', 'pdlName')
call CheckGroup(3, 'iWrite', 'pdlName')
call CheckGroup(3, 'iApply', 'pdlName')
call CheckGroup(3, 'iReset', 'pdlCommand')
call CheckGroup(4, '_run', 'pdlProcedure')
call CheckGroup(4, '.iCall', 'pdlProcedure')
call CheckGroup(4, 'iRead', 'pdlName')
call CheckGroup(4, 'iApply', 'pdlCommand')
call CheckGroup(5, 'Start', 'pdlProcedure')
call CheckGroup(5, 'iWrite', 'pdlName')
call CheckGroup(6, 'key', 'tclVarRef')
call CheckGroup(6, 'iRead', 'pdlProcedure')
call CheckGroup(7, '3_done', 'pdlProcedure')
call CheckGroup(7, 'iRead', 'pdlName')
call CheckGroup(8, '_v', 'pdlProcedure')
call CheckGroup(8, 'iRead', 'pdlProcedure')
call CheckGroup(9, '0B', 'pdlNumber')
call CheckGroup(9, 'expr', 'tclCommand')
call CheckGroup(9, 'iRead', 'pdlName')
call CheckGroup(10, '0X', 'pdlNumber')
call CheckGroup(10, '[format', 'tclEmbeddedStatement')
call CheckGroup(10, 'format', 'tclCommand')
call CheckGroup(11, '0b', 'tclString')
call CheckGroup(11, '_sib', 'tclString')
call CheckGroup(12, '0x', 'tclComment')
call CheckGroup(12, '_sib', 'tclComment')
call CheckGroup(13, 'iCall', '')
call CheckGroup(13, 'iRead', 'pdlName')
call CheckGroup(14, '3', 'tclNumber')
call CheckGroup(14, 'iApply', 'pdlName')
call CheckGroup(15, 'iRead', 'tclVarRef')
call CheckGroup(15, 'iWrite', 'pdlName')
call CheckGroup(16, 'iApply', 'pdlCommand')
call CheckGroup(17, '[dict get $v bits', 'tclEmbeddedStatement')
call CheckGroup(17, '-so', 'pdlOption')
call CheckGroup(17, '[dict get $v mask', 'tclEmbeddedStatement')
call CheckGroup(17, 'iApply', 'pdlCommand')
" Tessent also stores computed vectors in Tcl dictionaries for later writes.
call setline(18, ['dict set values $r 0b$bits', 'dict set values pin 0b[dict get $src bits]',
      \ 'set value 0X${digits}', 'iWrite r 0x[::format %X $v]; iApply',
      \ 'dict set values pin "0b$bits"', 'dict set values pin {0b$bits}',
      \ 'regexp {^0x[A-F]+$} $text', 'regexp {0x$} $text', 'set name tag0b$bits'])
call CheckGroup(18, '0b', 'pdlNumber')
call CheckGroup(18, '$bits', 'tclVarRef')
call CheckGroup(19, '0b[', 'pdlNumber')
call CheckGroup(19, '$src', 'tclVarRef')
call CheckGroup(20, '0X', 'pdlNumber')
call CheckGroup(20, '$', 'tclVarRef')
call CheckGroup(21, '0x', 'pdlNumber')
call CheckGroup(21, 'format', 'tclCommand')
call CheckGroup(21, 'iApply', 'pdlCommand')
call CheckGroup(22, '0b', 'tclString')
call CheckGroup(23, '0b', '')
call CheckGroup(24, '0x', '')
call CheckGroup(25, '0x', '')
call CheckGroup(26, '0b', '')
call setline(27, ['regexp {(0x[A-F]+)} $s', 'regexp {^word 0x[A-F]+$} $s',
      \ 'dict set values pin {some 0x$bits}', 'dict set values top $key 0x$bits',
      \ 'set value \', '  0b[dict get $src bits]', 'iApply'])
for line in range(27, 29)
  call CheckGroup(line, '0x', '')
endfor
call CheckGroup(30, '0x', 'pdlNumber')
call CheckGroup(32, '0b', 'pdlNumber')
call CheckGroup(33, 'iApply', 'pdlCommand')
" Tcl variable references allow more names than an IEEE level-0 argument.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/tcl-variables.pdl')
call setline(1, ['iWrite $_target 0b$_bits', 'iCall $_inst.iRead iApply',
      \ 'iRead r[$_hi:$_lo] iWrite', 'iWrite $2 iApply',
      \ 'iNote "value $::_scope::_value and $3"',
      \ 'iWrite r 0x$4', 'set text $data(iApply); iReset',
      \ 'iNote {literal $_name $2}', 'iWrite $reg($index) iApply'])
call CheckGroup(1, '$_target', 'tclVarRef')
call CheckGroup(1, '$_bits', 'tclVarRef')
call CheckGroup(2, '$_inst', 'tclVarRef')
call CheckGroup(2, 'iRead', 'pdlProcedure')
call CheckGroup(2, 'iApply', 'pdlName')
call CheckGroup(3, '$_hi', 'tclVarRef')
call CheckGroup(3, '$_lo', 'tclVarRef')
call CheckGroup(3, 'iWrite', 'pdlName')
call CheckGroup(4, '$2', 'tclVarRef')
call CheckGroup(4, 'iApply', 'pdlName')
call CheckGroup(5, '_value', 'tclVarRef')
call CheckGroup(5, '$3', 'tclVarRef')
call CheckGroup(6, '0x', 'pdlNumber')
call CheckGroup(6, '$4', 'tclVarRef')
call CheckGroup(7, 'iApply', '')
call CheckGroup(7, 'iReset', 'pdlCommand')
call CheckGroup(8, '$_name', 'pdlMessage')
call CheckGroup(9, '$index', 'tclVarRef')
call CheckGroup(9, 'iApply', 'pdlName')

" Tcl namespace separators have two or more colons. A single colon
" separates PDL bounds or starts literal text after a substitution.
call setline(1, ['iCall f $:::x $ns:: iRead; iReset',
      \ 'iCall $ns:::unit.iWrite iRead; iReset',
      \ 'iRead r[$:::hi:$ns::::lo] iApply; iReset',
      \ 'iCall f $x:suffix iRead; iReset',
      \ 'iWrite $(key; iApply; # tag) iRead; iReset',
      \ 'iCall $().iWrite iRead; iReset',
      \ 'set (key) {iRead}; iApply', 'set ns:::x {iRead}; iApply',
      \ 'iNote {literal $:::x $(key)}; iReset',
      \ 'iWrite r 0x$(key); iReset', 'iRunLoop $(cycles) -tck; iReset'])
call CheckGroup(1, '$:::x', 'tclVarRef')
call CheckGroup(1, ':: iRead', 'tclVarRef')
call CheckGroup(2, 'unit', 'tclVarRef')
call CheckGroup(2, 'iWrite', 'pdlProcedure')
call CheckGroup(3, 'hi', 'tclVarRef')
call CheckGroup(3, ':$', '')
call CheckGroup(3, 'lo', 'tclVarRef')
call CheckGroup(3, 'iApply', 'pdlName')
call CheckGroup(4, ':suffix', '')
call CheckGroup(5, '$(', 'tclVarRef')
call CheckGroup(5, 'iApply', '')
call CheckGroup(6, 'iWrite', 'pdlProcedure')
for row in [1, 2, 4, 5, 6]
  call CheckGroup(row, 'iRead', 'pdlName')
  call CheckGroup(row, 'iReset', 'pdlCommand')
endfor
for row in [7, 8]
  call CheckGroup(row, 'iRead', 'pdlMessage')
  call CheckGroup(row, 'iApply', 'pdlCommand')
endfor
call CheckGroup(9, '$:::x', 'pdlMessage')
call CheckGroup(9, '$(key)', 'pdlMessage')
call CheckGroup(10, '0x', 'pdlNumber')
call CheckGroup(10, '$(', 'tclVarRef')
call CheckGroup(11, '$(', 'tclVarRef')
call CheckGroup(11, '-tck', 'pdlOption')

" Colons after a closed substitution are part of the surrounding word.
for prefix in ['$(key)', '$regs(key)', '${name}', '[set name]']
  for sep in [':', '::', ':::', '::::']
    let word = prefix . sep . 'iWrite iRead; iReset'
    call setline(1, 'iCall f ' . word)
    call CheckGroup(1, 'iWrite', 'pdlName')
    call CheckGroup(1, 'iRead', 'pdlName')
    call CheckGroup(1, 'iReset', 'pdlCommand')
    if sep !=# ':'
      call setline(1, 'iCall ' . word)
      call CheckGroup(1, 'iWrite', 'pdlProcedure')
      call CheckGroup(1, 'iRead', 'pdlName')
      call CheckGroup(1, 'iReset', 'pdlCommand')
    endif
  endfor
endfor

" IEEE 8.2. A Tcl array index is data, with substitutions inside it.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/array-keys.pdl')
let keys = ['', 'iWrite-iApply', 'iWrite iApply', 'iWrite; # iApply',
      \ 'iWrite\)iApply', '$name-1', '$keys(iWrite)', '[iGetStatus]',
      \ '[dict get $map iWrite]']
call setline(1, map(copy(keys), '"iWrite $regs(" . v:val . ") iRead; iReset"'))
for row in range(1, len(keys))
  call CheckGroup(row, '$regs', 'tclVarRef')
  call CheckGroup(row, 'iRead', 'pdlName')
  call CheckGroup(row, 'iReset', 'pdlCommand')
endfor
for row in range(2, 5)
  call CheckGroup(row, 'iApply', '')
endfor
call CheckGroup(6, '$name', 'tclVarRef')
call CheckGroup(7, '$keys', 'tclVarRef')
call CheckGroup(8, 'iGetStatus', 'pdlCommand')
call CheckGroup(9, 'dict', 'tclCommand')
call CheckGroup(9, '$map', 'tclVarRef')
call setline(10, ['iCall $units(block-1).iWrite iRead; iApply',
      \ 'iRead r[$index(high-bit):0] iWrite; iReset',
      \ 'set table(iRead-iWrite) {iReset}; iApply',
      \ 'set table() {iRead}; iReset',
      \ 'iNote {literal $regs(iWrite; # iApply)}; iReset'])
call CheckGroup(10, 'iWrite', 'pdlProcedure')
call CheckGroup(10, 'iRead', 'pdlName')
call CheckGroup(11, 'iWrite', 'pdlName')
call CheckGroup(12, 'iRead', '')
call CheckGroup(12, 'iReset', 'pdlMessage')
call CheckGroup(12, 'iApply', 'pdlCommand')
call CheckGroup(13, 'iRead', 'pdlMessage')
call CheckGroup(14, 'iApply', 'pdlMessage')
call CheckGroup(14, 'iReset', 'pdlCommand')
call setline(15, ['iWrite $regs([dict get [dict get $maps example] iCall]) iRead; iApply',
      \ 'iCall f $regs(a\[iWrite\]) iReset', 'iWrite $regs(open', 'iApply',
      \ 'iRead $regs([unfinished) 0', 'iReset'])
call CheckGroup(15, '$maps', 'tclVarRef')
call CheckGroup(15, 'iRead', 'pdlName')
call CheckGroup(15, 'iApply', 'pdlCommand')
call CheckGroup(16, 'iWrite', '')
call CheckGroup(16, 'iReset', 'pdlName')
call CheckGroup(18, 'iApply', 'pdlCommand')
call CheckGroup(20, 'iReset', 'pdlCommand')

call setline(21, ['iWrite $regs($keys(a\)b)) iRead; iApply',
      \ 'iWrite $regs([dict get $map a\[b]) iRead; iApply'])
for row in [21, 22]
  call CheckGroup(row, 'iRead', 'pdlName')
  call CheckGroup(row, 'iApply', 'pdlCommand')
endfor
call setline(23, ['iCall $units(block-1)$suffix.iRead iWrite',
      \ 'iCall $units(block-1)[dict get $map key].iRead iWrite'])
call CheckGroup(23, '$suffix', 'tclVarRef')
call CheckGroup(24, 'dict', 'tclCommand')
for row in [23, 24]
  call CheckGroup(row, 'iRead', 'pdlProcedure')
  call CheckGroup(row, 'iWrite', 'pdlName')
endfor

" A nested substitution cannot end the outer key or start a comment in it.
for key in ['$map($ids(port))', '$map($ids(a\)b))', '$map([expr {(2+3)}])',
      \ '[list [list [list x]]]', '${name)}', '$map($ids($ports(pin)))']
  call setline(1, ['iWrite $regs(' . key . '; iApply; # note) iRead; iReset',
        \ 'iCall $units(' . key . ').iWrite iRead; iReset',
        \ 'iRead r[$range(' . key . '):0] iWrite; iReset'])
  call CheckGroup(1, 'iApply', '')
  call CheckGroup(1, '# note', '')
  call CheckGroup(1, 'iRead', 'pdlName')
  call CheckGroup(2, 'iWrite', 'pdlProcedure')
  call CheckGroup(2, 'iRead', 'pdlName')
  call CheckGroup(3, '0]', 'tclNumber')
  call CheckGroup(3, 'iWrite', 'pdlName')
  for row in [1, 2, 3]
    call CheckGroup(row, 'iReset', 'pdlCommand')
  endfor
endfor
call setline(1, ['iCall f $regs($keys(port)\', '  iApply; # tag) iRead; iReset'])
call CheckGroup(1, '$keys', 'tclVarRef')
call CheckGroup(1, '\', 'tclLineContinue')
call CheckGroup(2, 'iApply', '')
call CheckGroup(2, 'iRead', 'pdlName')
call CheckGroup(2, 'iReset', 'pdlCommand')

" Delimiters inside a nested command are local to that command.
for key in ['$map([lindex {foo [} 0])', '[lindex {foo [} 0]',
      \ repeat('$map(', 12) . 'pin' . repeat(')', 12)]
  call setline(1, ['iWrite $regs(' . key . '; iApply; # tag) iRead; iReset',
        \ 'iCall $units(' . key . ').iWrite iRead; iReset'])
  call CheckGroup(1, 'iApply', '')
  call CheckGroup(1, 'iRead', 'pdlName')
  call CheckGroup(1, 'iReset', 'pdlCommand')
  call CheckGroup(2, 'iWrite', 'pdlProcedure')
  call CheckGroup(2, 'iRead', 'pdlName')
  call CheckGroup(2, 'iReset', 'pdlCommand')
  for [left, right] in [['[', ']'], ['(', ')'], ['\[', '\]']]
    call setline(3, ['iRead r' . left . '$a(' . key . '):0' . right . ' iWrite; iReset',
          \ 'iRead r' . left . '7:$a(' . key . ')' . right . ' iWrite; iReset'])
    call CheckGroup(3, '0' . right, 'tclNumber')
    call CheckGroup(4, '7:', 'tclNumber')
    for row in [3, 4]
      call CheckGroup(row, 'iWrite', 'pdlName')
      call CheckGroup(row, 'iReset', 'pdlCommand')
    endfor
  endfor
endfor
call setline(1, ['iWrite $regs([expr {1+\', '  2}]; iApply; # tag) iRead; iReset'])
call CheckGroup(1, 'expr', 'tclCommand')
call CheckGroup(2, 'iApply', '')
call CheckGroup(2, 'iRead', 'pdlName')
call CheckGroup(2, 'iReset', 'pdlCommand')
" Remove the earlier set table(...) line. Its ) would close the unfinished key.
%delete _
call setline(1, ['iWrite $a(key', '  iApply; # text) iRead; iReset',
      \ 'iCall $units($ids(port)', '  name).iWrite iRead; iReset',
      \ 'iWrite $a(unfinished', 'iApply; iCall $units(key).iRead iWrite'])
syntax sync fromstart
call CheckGroup(2, 'iApply', '')
call CheckGroup(2, 'iRead', 'pdlName')
call CheckGroup(2, 'iReset', 'pdlCommand')
call CheckGroup(4, 'iWrite', 'pdlProcedure')
call CheckGroup(4, 'iRead', 'pdlName')
call CheckGroup(6, 'iApply', 'pdlCommand')
call CheckGroup(6, 'iRead', 'pdlProcedure')
call setline(1, ['iWrite $regs($ids(port)', 'iApply; # \)',
      \ 'iWrite $a($map(x)', '  $b(c); iApply; # tag) iRead; iReset',
      \ 'iCall $a(key', '  \) $b(c)).iWrite iRead; iReset'])
syntax sync fromstart
call CheckGroup(2, 'iApply', 'pdlCommand')
call CheckGroup(2, '#', 'tclComment')
call CheckGroup(4, '$b', 'tclVarRef')
call CheckGroup(4, 'iApply', '')
call CheckGroup(4, 'iRead', 'pdlName')
call CheckGroup(4, 'iReset', 'pdlCommand')
call CheckGroup(6, 'iWrite', 'pdlProcedure')
call CheckGroup(6, 'iRead', 'pdlName')
" Plain newlines in a Tcl array index are part of the word. Balance nested
" substitutions before deciding whether an unfinished word can continue.
call setline(1, ['iWrite $a(first', '  middle\(; iApply; # tag', '  end) iRead; iReset',
      \ 'iCall $units(id', '  $b($c(key))', '  name).iWrite iRead; iReset',
      \ 'iRead r[$regs(a', ' # iApply', ' b):0] iWrite; iReset'])
syntax sync fromstart
call CheckGroup(2, 'iApply', '')
call CheckGroup(2, '#', '')
call CheckGroup(3, 'iRead', 'pdlName')
call CheckGroup(3, 'iReset', 'pdlCommand')
call CheckGroup(5, '$c', 'tclVarRef')
call CheckGroup(6, 'iWrite', 'pdlProcedure')
call CheckGroup(6, 'iRead', 'pdlName')
call CheckGroup(8, 'iApply', '')
call CheckGroup(9, '0]', 'tclNumber')
call CheckGroup(9, 'iWrite', 'pdlName')
call CheckGroup(9, 'iReset', 'pdlCommand')
call setline(1, ['iWrite $a(first', '  $b(', '    key); iApply; # tag) iRead; iReset',
      \ 'iWrite $a(unclosed', 'iApply; # \)', 'iCall $units($b(key)).iRead iWrite'])
syntax sync fromstart
call CheckGroup(3, 'iApply', '')
call CheckGroup(3, 'iRead', 'pdlName')
call CheckGroup(3, 'iReset', 'pdlCommand')
call CheckGroup(5, 'iApply', 'pdlCommand')
call CheckGroup(6, 'iRead', 'pdlProcedure')
call CheckGroup(6, 'iWrite', 'pdlName')
" The lookahead must cross newlines inside both kinds of substitution.
call setline(1, ['iWrite $a(first', '  $b(second', '   mid',
      \ '   third); iApply; # tag) iRead; iReset',
      \ 'iWrite $a(first', '  [format {a', 'b}]; iApply; # tag) iRead; iReset'])
syntax sync fromstart
call CheckGroup(2, '$b', 'tclVarRef')
call CheckGroup(6, 'format', 'tclCommand')
for row in [4, 7]
  call CheckGroup(row, 'iApply', '')
  call CheckGroup(row, 'iRead', 'pdlName')
  call CheckGroup(row, 'iReset', 'pdlCommand')
endfor
" Each child should stop at its own close without scanning the line again.
let saved_col = &l:synmaxcol
setlocal synmaxcol=0
call setline(8, 'iRead r[$a(' . repeat('$b(x)', 6400) . '):0] iWrite; iReset')
call CheckGroup(8, '0]', 'tclNumber')
call CheckGroup(8, 'iWrite', 'pdlName')
call CheckGroup(8, 'iReset', 'pdlCommand')
" Escapes inside a list must not restart the search for every later escape.
call setline(9, 'iWrite $a([list ' . repeat('\[', 6400) . ']) iRead; iReset')
call setline(10, 'iWrite $a(' . repeat('[list x]', 3200) . ') iRead; iReset')
for row in [9, 10]
  call CheckGroup(row, 'iRead', 'pdlName')
  call CheckGroup(row, 'iReset', 'pdlCommand')
endfor
let &l:synmaxcol = saved_col
" A key can contain a command split across lines inside another lookup.
call setline(1, ['iWrite $a(first', '  $b(second', '  [format {a', 'b}]',
      \ '   third); iApply; # tag) iRead; iReset',
      \ 'iCall $units(first', '  [list [format {a', 'b}]]).iWrite iRead; iReset'])
syntax sync fromstart
call CheckGroup(3, 'format', 'tclCommand')
call CheckGroup(5, 'iApply', '')
call CheckGroup(5, 'iRead', 'pdlName')
call CheckGroup(5, 'iReset', 'pdlCommand')
call CheckGroup(8, 'iWrite', 'pdlProcedure')
call CheckGroup(8, 'iRead', 'pdlName')
" Braced text in the nested command can contain a literal bracket.
call setline(1, ['iWrite $a(first', '  $b([format {a', 'b[}])',
      \ '; iApply; # tag) iRead; iReset', 'iCall $units(first',
      \ '  [list [list [format {a', 'b}]]]).iWrite iRead; iReset'])
syntax sync fromstart
call CheckGroup(4, 'iApply', '')
call CheckGroup(4, 'iRead', 'pdlName')
call CheckGroup(4, 'iReset', 'pdlCommand')
call CheckGroup(7, 'iWrite', 'pdlProcedure')
call CheckGroup(7, 'iRead', 'pdlName')
call setline(8, ['iCall $a([unfinished).iWrite iRead; iReset',
      \ 'iForcePort pin\[\[7\] Z; iApply'])
call CheckGroup(8, 'iWrite', 'pdlProcedure')
call CheckGroup(8, 'iRead', 'pdlName')
call CheckGroup(9, '7', 'tclNumber')
call CheckGroup(9, 'Z', 'pdlPortValue')
call setline(1, ['iWrite $a(first'] + repeat(['  iApply; # data'], 31)
      \ + ['  end) iRead; iReset', 'iWrite $a(unfinished', 'iApply; # \)'])
syntax sync fromstart
call CheckGroup(2, 'iApply', '')
call CheckGroup(32, 'iApply', '')
call CheckGroup(33, 'iRead', 'pdlName')
call CheckGroup(33, 'iReset', 'pdlCommand')
call CheckGroup(35, 'iApply', 'pdlCommand')
" Plain Tcl indices can be longer than the nested substitution preview.
let middle = repeat(['  iApply; # data'], 32)
for [first, last, token, role] in [
      \ ['iWrite $a(first', 'end) iRead; iReset', 'iRead', 'pdlName'],
      \ ['iCall $units(first', 'end).iWrite iRead; iReset', 'iWrite', 'pdlProcedure'],
      \ ['iRead r[$hi(first', 'end):0] iWrite; iReset', 'iWrite', 'pdlName'],
      \ ['iForcePort $pads(first', 'end) Z; iReset', 'Z', 'pdlPortValue']]
  call setline(1, [first] + middle + [last])
  syntax sync fromstart
  call CheckGroup(2, 'iApply', '')
  call CheckGroup(33, '#', '')
  call CheckGroup(34, token, role)
  call CheckGroup(34, 'iReset', 'pdlCommand')
endfor
for part in ['a\)b', '$b(x)', '$b([format {a}])', '[format {a[}]', '${key)}',
      \ '[format {a] )}]', '[format "a] )"]', '[format {a {b} [}]']
  call setline(1, ['iCall $units(first'] + repeat(['  ' . part . '; iApply; # data'], 32)
        \ + ['end).iWrite iRead; iReset'])
  syntax sync fromstart
  call CheckGroup(2, 'iApply', '')
  call CheckGroup(34, 'iWrite', 'pdlProcedure')
  call CheckGroup(34, 'iRead', 'pdlName')
  call CheckGroup(34, 'iReset', 'pdlCommand')
endfor
call setline(1, 'iWrite $a([format {a] )}]; iApply; # text) iRead; iReset')
syntax sync fromstart
call CheckGroup(1, 'iApply', '')
call CheckGroup(1, 'iRead', 'pdlName')
call CheckGroup(1, 'iReset', 'pdlCommand')
for part in ['[format {a {b}}]', '[format "[list x]"]', '[format a{]']
  call setline(1, ['iWrite $a(first', '  ' . part . '; iApply; # data) iRead; iReset'])
  syntax sync fromstart
  call CheckGroup(2, 'iApply', '')
  call CheckGroup(2, 'iRead', 'pdlName')
  call CheckGroup(2, 'iReset', 'pdlCommand')
endfor
call setline(1, ['iWrite $a(unfinished'] + middle + ['iApply; # \)', 'iReset'])
syntax sync fromstart
call CheckGroup(2, 'iApply', 'pdlCommand')
call CheckGroup(34, 'iApply', 'pdlCommand')
call CheckGroup(35, 'iReset', 'pdlCommand')
unlet middle
" Tcl 8.6 accepts a literal ( in an index. Only a variable opens a child.
call setline(1, ['iWrite $a(foo(bar) iRead; iReset'] + repeat(['iApply'], 64)
      \ + ['iNote x); iReset'])
syntax sync fromstart
call CheckGroup(1, 'iRead', 'pdlName')
call CheckGroup(1, 'iReset', 'pdlCommand')
call CheckGroup(2, 'iApply', 'pdlCommand')
call CheckGroup(65, 'iApply', 'pdlCommand')
call CheckGroup(66, 'iNote', 'pdlCommand')
call setline(1, ['iWrite $a(first', 'iApply; # text', 'set table(iRead-iWrite) iCall; iReset'])
syntax sync fromstart
call CheckGroup(2, 'iApply', '')
call CheckGroup(3, 'iCall', 'pdlName')
call CheckGroup(3, 'iReset', 'pdlCommand')
for key in ['foo(bar', '\$b(x', '$b(x)(foo', '$b(x(y)', '$::b(x(y)', '$(x(y)']
  call setline(1, 'iWrite $a(' . key . ') iRead; iReset')
  syntax sync fromstart
  call CheckGroup(1, 'iRead', 'pdlName')
  call CheckGroup(1, 'iReset', 'pdlCommand')
endfor
syntax sync fromstart

" Dictionary keys and data are not PDL commands. A dict for body is a script.
call setline(1, ['dict set flags iRead iWrite; iApply',
      \ 'iCall [dict get $procs iScan].iWrite iReset',
      \ 'set x [dict create iApply {iReset; iRead}]; iWrite r 1',
      \ 'if {[dict exists $d iRead]} {iApply}',
      \ 'dict set regs iScan [iGetReadData r -hex]; iReset',
      \ 'dict for {name data} $regs {iWrite $name $data; iApply}',
      \ 'iNote "[dict get $data iRead] [iGetStatus]"',
      \ 'dict set d iRead 0b$_bits; iReset',
      \ 'iWrite dict iRead; iCall dict iApply'])
for [row, token] in [[1, 'iRead'], [1, 'iWrite'], [2, 'iScan'], [3, 'iApply'],
      \ [3, 'iReset'], [4, 'iRead'], [5, 'iScan'], [7, 'iRead'], [8, 'iRead']]
  let column = stridx(getline(row), token) + 1
  call assert_true(column > 0)
  call assert_notequal('pdlCommand', synIDattr(synID(row, column, 1), 'name'), getline(row))
endfor
call CheckGroup(1, 'iApply', 'pdlCommand')
call CheckGroup(2, 'iWrite', 'pdlProcedure')
call CheckGroup(2, 'iReset', 'pdlName')
call CheckGroup(3, 'iWrite', 'pdlCommand')
call CheckGroup(4, 'iApply', 'pdlCommand')
call CheckGroup(5, 'iGetReadData', 'pdlCommand')
call CheckGroup(5, '-hex', 'pdlOption')
call CheckGroup(5, 'iReset', 'pdlCommand')
call CheckGroup(6, 'iWrite', 'pdlCommand')
call CheckGroup(6, 'iApply', 'pdlCommand')
call CheckGroup(7, 'iGetStatus', 'pdlCommand')
call CheckGroup(8, '0b', 'pdlNumber')
call CheckGroup(8, '$_bits', 'tclVarRef')
call CheckGroup(9, 'iRead', 'pdlName')
call CheckGroup(9, 'iApply', 'pdlName')
call setline(10, ['set 2 {iWrite}; iReset', 'dict set d pin {0b1}; iApply',
      \ 'dict set d pin {a{b; iRead} c}; iReset',
      \ 'dict set d pin prefix{foo; iApply', 'dict set d pin prefix"foo; iReset',
      \ 'dict set d pin "iApply"; iRead r 0', 'iApply'])
call CheckGroup(10, 'iWrite', 'pdlMessage')
call CheckGroup(10, 'iReset', 'pdlCommand')
call CheckGroup(11, '0b1', 'pdlNumber')
call CheckGroup(12, 'iRead', '')
call CheckGroup(12, 'iReset', 'pdlCommand')
call CheckGroup(13, 'iApply', 'pdlCommand')
call CheckGroup(14, 'iReset', 'pdlCommand')
call CheckGroup(15, 'iApply', 'tclString')
call CheckGroup(15, 'iRead', 'pdlCommand')
call CheckGroup(16, 'iApply', 'pdlCommand')
for operation in ['append', 'incr', 'lappend', 'remove', 'replace', 'unset']
  call setline(17, 'dict ' . operation . ' d iRead 1; iApply')
  call CheckGroup(17, 'iRead', '')
  call CheckGroup(17, 'iApply', 'pdlCommand')
endfor
call setline(18, ['dict merge $d {iRead 0}; iReset',
      \ 'dict size {iRead 0}; iApply', 'dict info {iRead 0}; iApply',
      \ 'dict update d key var {iRead r; iApply}', 'dict with d {iRead r; iApply}'])
for row in range(18, 20)
  call CheckGroup(row, 'iRead', '')
endfor
for row in [21, 22]
  call CheckGroup(row, 'iRead', 'pdlCommand')
  call CheckGroup(row, 'iApply', 'pdlCommand')
endfor
" An escaped space stays in the word. Only an unescaped space starts a list.
for [prefix, literal] in [['dict set d', ''], ['display_message', 'pdlMessage']]
  let first = line('$') + 1
  call setline(first, [prefix . ' x\\ {iRead; iReset}; iApply',
        \ prefix . ' \', '{iRead; iReset}; iApply',
        \ prefix . ' x\ {; iApply', 'iReset'])
  for row in [first, first + 2]
    call CheckGroup(row, 'iRead', literal)
    call CheckGroup(row, 'iApply', 'pdlCommand')
  endfor
  call CheckGroup(first + 3, 'iApply', 'pdlCommand')
  call CheckGroup(first + 4, 'iReset', 'pdlCommand')
endfor

" A quote in a procedure's opening comment must not hide later commands.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/computed-definitions.pdl')
call setline(1, ['iProc ${name}_run {iRead} {# "iWrite',
      \ '  iApply', '}', 'iReset',
      \ 'iTopProc pre${n}3_run {{iCall 0xFF}} {# iWrite',
      \ '  iRead r 0', '}',
      \ 'iProc $names(key)_run {iRead} { iApply }',
      \ 'iProc [dict get $names key]_run {iRead} { iApply }',
      \ 'iProc \', '  $name {iRead} { iApply }',
      \ 'iProc name $formals {# iRead', '  iApply', '}'])
call CheckGroup(1, 'name', 'tclVarRef')
call CheckGroup(1, '_run', 'pdlProcedure')
call CheckGroup(1, 'iRead', 'pdlName')
call CheckGroup(1, 'iWrite', 'tclComment')
call CheckGroup(2, 'iApply', 'pdlCommand')
call CheckGroup(4, 'iReset', 'pdlCommand')
call CheckGroup(5, 'pre', 'pdlProcedure')
call CheckGroup(5, '3_run', 'pdlProcedure')
call CheckGroup(5, 'iCall', 'pdlName')
call CheckGroup(5, '0xFF', 'pdlNumber')
call CheckGroup(5, 'iWrite', 'tclComment')
call CheckGroup(6, 'iRead', 'pdlCommand')
call CheckGroup(8, 'key', '')
call CheckGroup(9, 'dict', 'tclCommand')
for i in [8, 9, 11]
  call CheckGroup(i, '$name', 'tclVarRef')
  call CheckGroup(i, 'iRead', 'pdlName')
  call CheckGroup(i, 'iApply', 'pdlCommand')
endfor
call CheckGroup(8, '_run', 'pdlProcedure')
call CheckGroup(9, '_run', 'pdlProcedure')
call CheckGroup(10, '\', 'tclLineContinue')
call CheckGroup(12, '$formals', 'tclVarRef')
call CheckGroup(12, 'iRead', 'tclComment')
call CheckGroup(13, 'iApply', 'pdlCommand')
" Level-1 Tcl can delimit the same references with braces.
call setline(1, ['iCall foo ${arg} iWrite; iApply', 'iRead ${ns::reg} iCall',
      \ 'iWrite reg[${hi}:${lo}] iReset', 'iCall proc ${a} ${b} \',
      \ '  iRead', 'iCall foo ${arg} "iWrite $value"', 'iReset',
      \ 'iWrite r [iGetReadData ${reg} -hex]'])
call CheckGroup(1, '${arg}', 'tclVarRef')
call CheckGroup(1, 'iWrite', 'pdlName')
call CheckGroup(1, 'iApply', 'pdlCommand')
call CheckGroup(2, 'ns::reg', 'tclVarRef')
call CheckGroup(2, 'iCall', 'pdlName')
call CheckGroup(3, 'hi', 'tclVarRef')
call CheckGroup(3, 'lo', 'tclVarRef')
call CheckGroup(3, 'iReset', 'pdlName')
call CheckGroup(4, '\', 'tclLineContinue')
call CheckGroup(5, 'iRead', 'pdlName')
call CheckGroup(6, 'iWrite', 'tclString')
call CheckGroup(6, '$value', 'tclVarRef')
call CheckGroup(7, 'iReset', 'pdlCommand')
call CheckGroup(8, 'iGetReadData', 'pdlCommand')
call CheckGroup(8, '-hex', 'pdlOption')
call setline(1, ['iWrite $::reg iApply', 'iCall foo $::ns::arg iWrite iRead; iReset'])
call CheckGroup(1, '$::reg', 'tclVarRef')
call CheckGroup(1, 'iApply', 'pdlName')
call CheckGroup(2, 'arg', 'tclVarRef')
call CheckGroup(2, 'iWrite', 'pdlName')
call CheckGroup(2, 'iRead', 'pdlName')
call CheckGroup(2, 'iReset', 'pdlCommand')
" Whitespace between Tcl words isn't part of the operand or procedure.
call setline(1, ['iWrite   iApply  1', 'iCall  setup   iRead', 'iProc  foo {} {}',
      \ 'iCall   "iApply"', 'iCall \', '   "iRead"', 'iApply'])
call CheckGroup(1, '   iApply', '')
call CheckGroup(1, 'iApply', 'pdlName')
call CheckGroup(2, '  setup', '')
call CheckGroup(2, '   iRead', '')
call CheckGroup(2, 'iRead', 'pdlName')
call CheckGroup(3, '  foo', '')
call CheckGroup(3, 'foo', 'pdlProcedure')
call CheckGroup(4, 'iApply', 'tclString')
call CheckGroup(6, 'iRead', 'tclString')
call CheckGroup(7, 'iApply', 'pdlCommand')

" IEEE count-first and the option-first spelling in Synopsys SLM patterns.
call setline(1, ['iRunLoop 4 -tck', 'iRunLoop -tck 4'])
call CheckGroup(1, '-tck', 'pdlOption')
call CheckGroup(2, '-tck', 'pdlOption')

" Synopsys TestMAX PDL-1008. The switch belongs to the level declaration.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/level.pdl')
call setline(1, ['iPDLLevel -level 0 -version STD_1687_2014', 'iPDLLevel \',
      \ '  -level 1', 'iPDLLevel 1 -version STD_1687_2014',
      \ 'return -level 1', 'iPDLLevel -level-extra 1', 'iPDLLevel', '-level 0',
      \ 'iCall iPDLLevel -level 1', 'get_icl_scope -level 1',
      \ 'iNote "iPDLLevel -level 1"', '# iPDLLevel -level 0', 'iPDLLevel-level 1'])
call CheckGroup(1, '-level', 'pdlLevelOption')
call CheckGroup(3, '-level', 'pdlLevelOption')
call CheckGroup(1, '-version', 'pdlOption')
call CheckGroup(1, 'STD_1687_2014', 'pdlConstant')
call CheckGroup(2, '\', 'tclLineContinue')
call CheckGroup(4, '1', 'tclNumber')
call CheckGroup(4, '-version', 'pdlOption')
for row in [5, 6, 8, 9, 10, 13]
  call CheckGroup(row, '-level', '')
endfor
call CheckGroup(11, '-level', 'tclString')
call CheckGroup(12, '-level', 'tclComment')

" K04 and T11 cover Tcl quoting and argument expansion in level declarations.
call setline(1, ['iPDLLevel "0" {-version} "STD_1687_2014"',
      \ 'iPDLLevel 1 {*}{-version STD_1687_2014}',
      \ 'iPDLLevel $n {*}{-version iApply}',
      \ 'iPDLLevel -level 1 -version {*}{iWrite}; iReset',
      \ 'iPDLLevel 1 -version STD_1687_2014'])
call CheckGroup(1, '0', 'tclString')
call CheckGroup(1, '-version', 'pdlMessage')
call CheckGroup(2, '-version', 'pdlMessage')
call CheckGroup(3, 'iApply', 'pdlMessage')
call CheckGroup(4, 'iWrite', 'pdlMessage')
call CheckGroup(4, 'iReset', 'pdlCommand')
call CheckGroup(5, 'STD_1687_2014', 'pdlConstant')

call setline(1, ['iScan tap 4 -si \', '  "0b11 00" -so \', '  {0b00 11}', 'iApply'])
call CheckGroup(1, '\', 'tclLineContinue')
call CheckGroup(2, '00"', 'tclString')
call CheckGroup(3, '11}', 'pdlNumber')
call CheckGroup(4, 'iApply', 'pdlCommand')

call setline(1, ['iScan tap 4 -si "0b01', 'iApply',
      \ 'iScan tap 4 -so "0xA', 'iRead r', 'iScan tap 4 -si "0b01', '11"'])
call CheckGroup(1, '-si', 'pdlOption')
call CheckGroup(2, 'iApply', 'pdlCommand')
call CheckGroup(3, '-so', 'pdlOption')
call CheckGroup(4, 'iRead', 'pdlCommand')
call CheckGroup(5, '-si', 'pdlOption')
call CheckGroup(6, '11', 'tclString')
call setline(1, 'iScan 8 -si "0xA5"')
call CheckGroup(1, '0xA5', 'tclString')

execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/long-note.pdl')
call setline(1, ['iNote -comment {'] + repeat(['  data'], 256) + ['  iRead}', 'iApply'])
call CheckGroup(258, 'iRead', 'pdlMessage')
call CheckGroup(259, 'iApply', 'pdlCommand')
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/long-scan.pdl')
call setline(1, ['iScan tap 1028 -si {0b'] + repeat(['  0101'], 256) + ['  xx11}', 'iApply'])
call CheckGroup(258, 'xx11', 'pdlNumber')
call CheckGroup(259, 'iApply', 'pdlCommand')

" Opt in before a fresh syntax load to select the newer exact group names.
let g:icl_pdl_modern_syntax_groups = 1
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/modern.icl')
call setline(1, ['AccessLink tap Of Generic {}', 'Instance u Of Generic {}'])
call CheckGroup(1, 'Of', 'iclLinkOf')
call CheckGroup(1, 'Generic', 'iclConstant')
call CheckGroup(2, 'Of', 'iclTypeReference')
call CheckGroup(2, 'Generic', 'iclTypeName')
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/modern.pdl')
call setline(1, ['iScan 8 -si "0xA5" -so "0b1111', '0000"', 'iNote "0xA5"'])
call CheckGroup(1, '0xA5', 'pdlNumber')
call CheckGroup(2, '0000', 'pdlNumber')
call CheckGroup(3, '0xA5', 'tclString')
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/long-quoted.pdl')
call setline(1, ['iScan tap 1028 -so "0b'] + repeat(['  0101'], 256) + ['  xx11"', 'iApply'])
call CheckGroup(258, 'xx11', 'pdlNumber')
call CheckGroup(259, 'iApply', 'pdlCommand')
unlet g:icl_pdl_modern_syntax_groups

" A long token must not exhaust 'maxmempattern' when syntax covers the full line.
let long_word = repeat('a', 16384)
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/long-procedure.pdl')
setlocal synmaxcol=0
call setline(1, ['iProc ' . long_word . '_run {iRead} { iApply }', 'iReset'])
call CheckGroup(1, '_run', 'pdlProcedure')
call CheckGroup(1, 'iRead', 'pdlName')
call CheckGroup(2, 'iReset', 'pdlCommand')
call setline(3, 'iCall $ns' . repeat('::a', 16384) . '_foo iRead')
call CheckGroup(3, '_foo', 'tclVarRef')
call CheckGroup(3, 'iRead', 'pdlName')
call setline(4, 'iWrite reg[$ns' . repeat('::a', 16384) . '::hi:0] iRead')
call CheckGroup(4, '::hi', 'tclVarRef')
call CheckGroup(4, 'iRead', 'pdlName')
" A braced-data search over the gap before a quote can stall the editor.
call setline(5, 'iProc' . repeat(' ', 65536) . '"run' . repeat('a', 65536) . '" {iRead} {iReset}')
call CheckGroup(5, 'run', 'tclString')
call CheckGroup(5, 'iRead', 'pdlName')
call CheckGroup(5, 'iReset', 'pdlCommand')
" IEEE 7.9.8 permits an instance path and namespace before the procedure.
" An adjacent Tcl substitution continues that word. A gap starts an argument.
let path = repeat('unit.', 8192) . 'vendor::run'
call setline(6, 'iCall ' . path . ' iWrite; iApply')
call CheckGroup(6, 'vendor::run', 'pdlProcedure')
call CheckGroup(6, 'iWrite', 'pdlName')
for suffix in ['${site}', '[set site]']
  for gap in ['', ' ', "\t"]
    call setline(7, 'iCall ' . path . gap . suffix . '::iRead iWrite; iApply')
    call CheckGroup(7, 'run', 'pdlProcedure')
    call CheckGroup(7, 'iRead', empty(gap) ? 'pdlProcedure' : 'pdlName')
    call CheckGroup(7, 'iWrite', 'pdlName')
    call CheckGroup(7, 'iApply', 'pdlCommand')
  endfor
endfor
unlet path

" Query the last bit of an actual 4096-bit state before visiting the header.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/mirror.pdl')
setlocal synmaxcol=0
call setline(1, readfile(cases . 'ours/tessent_golden/limits/Mirror4096.pdl'))
let state_line = search('^\s*iState ', 'nw')
call assert_true(strlen(getline(state_line)) > 4096)
call assert_equal('pdlNumber', synIDattr(synID(state_line, strlen(getline(state_line)), 1), 'name'))
call CheckGroup(state_line + 1, 'iRead', 'pdlCommand')

" Reload syntax with Vim's backtracking engine as the user's preference.
let saved_engine = &regexpengine
let saved_memory = &maxmempattern
try
  set regexpengine=1
  execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/long-comments.icl')
  setlocal synmaxcol=0
  call setline(1, ['Module /*' . long_word . ' end*/ Port {}',
        \ 'Parameter p = 8 /*' . repeat('*x', 8192) . "*/ 'hAB;",
        \ "#include '" . long_word . ".icl'", 'Module next {}'])
  call CheckGroup(1, 'end', 'iclBlockComment')
  call CheckGroup(1, 'Port', 'iclTypeName')
  call CheckGroup(2, 'hAB', 'iclNumber')
  call CheckGroup(3, '.icl', 'iclString')
  call CheckGroup(4, 'Module', 'iclTypeKeyword')
  for mode in [0, 1]
    let g:icl_pdl_modern_syntax_groups = mode
    execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/long-data-' . mode . '.pdl')
    setlocal synmaxcol=0
    call setline(1, ['iProc run {' . long_word . '_arg} {',
          \ '  iScan tap 16384 -si {0b' . repeat('1010', 4095) . 'xx11} -stable',
          \ '  iScan tap 65536 -so "0x' . repeat('ABCD ', 4095) . 'FExx"',
          \ '  iApply', '}'])
    call CheckGroup(1, '_arg', 'pdlName')
    call CheckGroup(2, 'xx11', 'pdlNumber')
    call CheckGroup(2, '-stable', 'pdlOption')
    call CheckGroup(3, 'FExx', mode ? 'pdlNumber' : 'tclString')
    call CheckGroup(4, 'iApply', 'pdlCommand')
    let gap = repeat(' ', 16384)
    call setline(6, ['iProc f' . gap . '{x}' . gap . '{ #iRead', '  iApply', '}',
          \ 'if' . gap . '{$x} { #iReset', '  iWrite r 0', '}'])
    call CheckGroup(6, 'x', 'pdlName')
    call CheckGroup(6, 'iRead', 'tclComment')
    call CheckGroup(7, 'iApply', 'pdlCommand')
    call CheckGroup(9, 'iReset', 'tclComment')
    call CheckGroup(10, 'iWrite', 'pdlCommand')
    " Braces avoid the Tcl runtime's recursive namespace pattern with engine 1.
    call setline(12, 'iWrite reg[${ns' . repeat('::a', 16384) . '::hi}:0] iRead')
    call CheckGroup(12, '::hi', 'tclVarRef')
    call CheckGroup(12, 'iRead', 'pdlName')
    call setline(13, ['display_message "' . long_word . '" -warning', 'iReset'])
    call CheckGroup(13, '-warning', 'pdlShellOption')
    call CheckGroup(14, 'iReset', 'pdlCommand')
    call setline(15, ['iWrite reg 0x[$convert(' . long_word . ') $n]; iApply',
          \ 'iRead [$lookup(' . long_word . ') $n].reg iWrite'])
    call CheckGroup(15, '0x', 'pdlNumber')
    call CheckGroup(15, 'iApply', 'pdlCommand')
    call CheckGroup(16, 'iWrite', 'pdlName')
    call setline(17, 'set x [iWrite r 1' . gap . '-ignore_when_value_already_present auto]')
    call CheckGroup(17, 'auto', 'pdlWriteMode')
  endfor
  call assert_equal(1, &regexpengine)
  call assert_equal(saved_memory, &maxmempattern)
finally
  let &regexpengine = saved_engine
  unlet! g:icl_pdl_modern_syntax_groups
endtry

execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/plain.tcl')
call assert_equal('tcl', &filetype)
call setline(1, 'iWrite register 0b1')
call assert_notequal('pdlCommand', synIDattr(synID(1, 1, 1), 'name'))
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/plain.cpp')
call assert_equal('cpp', &filetype)

" Reloading detection must keep user hooks, including ones on the same pattern.
let g:detected = []
let g:custom_hooks = []
autocmd FileType icl,pdl call add(g:detected, &filetype)
augroup vim_icl_pdl_modern
  autocmd BufNewFile *.icl,*.pdl call add(g:custom_hooks, expand('<afile>:e'))
augroup END
runtime ftdetect/icl_pdl.vim
runtime ftdetect/icl_pdl.vim
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/new.icl')
call assert_equal('icl', &filetype, 'new ICL buffer')
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/new.pdl')
call assert_equal('pdl', &filetype, 'new PDL buffer')
call assert_equal(['icl', 'pdl'], g:custom_hooks, 'surviving custom hooks')
call assert_equal(['icl', 'pdl'], g:detected, 'one detection per new file')

execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/keywords.icl')
for line in range(1, line('$'))
  call assert_match('^icl', synIDattr(synID(line, 1, 1), 'name'), getline(line))
endfor
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/keywords.pdl')
for line in range(1, line('$'))
  call assert_equal('pdlCommand', synIDattr(synID(line, 1, 1), 'name'), getline(line))
endfor

" Tcl names and arguments can use any IEEE or extension command spelling.
let spellings = map(getline(1, '$'), 'split(v:val)[0]') + ['iTopProc'] + commands
call assert_equal(33, len(uniq(sort(spellings))))
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/command-words.pdl')
for word in spellings
  let row = line('$')
  call setline(row, ['proc ' . word . ' {x} {iRead r 1; iApply; iReset}',
        \ 'proc ::demo::' . word . ' {' . word . ' {arg ' . word . '}} {iRead r 1; iApply; iReset}',
        \ word . '-mock tap 8 -si {0x01}; iReset -sync',
        \ 'iCall run[format %d $n]::' . word . ' iWrite; iReset -sync',
        \ tolower(word) . '; ' . word, ''])
  " IEEE 7.6(k) is case sensitive. Apply the same check to extensions.
  call CheckGroup(row + 4, tolower(word), '')
  call CheckGroup(row + 4, word, 'pdlCommand')
  call CheckGroup(row, word . ' {x}', '')
  call CheckGroup(row + 1, word . ' {', '')
  call CheckGroup(row + 1, word . ' {arg', '')
  call CheckGroup(row + 1, word . '}}', '')
  for script in [row, row + 1]
    call CheckGroup(script, 'iRead r', 'pdlCommand')
    call CheckGroup(script, 'iApply;', 'pdlCommand')
  endfor
  call CheckGroup(row + 2, word . '-mock', '')
  call CheckGroup(row + 2, '{0x01}', '')
  call CheckGroup(row + 2, 'iReset -sync', 'pdlCommand')
  call CheckGroup(row + 3, '$n', 'tclVarRef')
  call CheckGroup(row + 3, word . ' iWrite;', 'pdlProcedure')
  call CheckGroup(row + 3, 'iWrite;', 'pdlName')
  call CheckGroup(row + 3, 'iReset -sync', 'pdlCommand')
endfor
" A closing bracket can finish a nested substitution or the procedure word.
for suffix in ['::iRead', '.iRead', 'iRead', '_iRead', '3iRead', '[format %d $n]::iRead']
  let row = line('$')
  call setline(row, ['iCall run[format %d [llength [list $n]]]' . suffix . ' iWrite; iApply',
        \ 'iCall [', '  format %d [iGetReadData r]', ']' . suffix . ' iWrite; iApply',
        \ 'iCall run[format %d \', '  $n]' . suffix . ' iWrite; iApply', ''])
  call CheckGroup(row, '$n', 'tclVarRef')
  call CheckGroup(row + 2, 'iGetReadData', 'pdlCommand')
  call CheckGroup(row + 4, '\', 'tclLineContinue')
  for tail in [row, row + 3, row + 5]
    call CheckGroup(tail, 'iRead', 'pdlProcedure')
    call CheckGroup(tail, 'iWrite', 'pdlName')
    call CheckGroup(tail, 'iApply', 'pdlCommand')
  endfor
endfor
for gap in [' ', "\t", ' [format %d $n] ', ' $arg ', ' {iWrite} ', ' "iWrite" ']
  call setline(line('$'), 'iCall [format %d [llength [list $n]]]' . gap . 'iRead; iApply')
  call CheckGroup(line('$'), 'iRead', 'pdlName')
  call CheckGroup(line('$'), 'iApply', 'pdlCommand')
  call append('$', '')
endfor
let row = line('$')
call setline(row, ['iCall run[format %s [iGetReadData r[7:0] -hex]]::iRead iWrite',
      \ 'iCall [format %d $n]\', '  iRead; iApply', 'iCall [format %d $n]', 'iWrite r 1', ''])
call CheckGroup(row, 'iGetReadData', 'pdlCommand')
call CheckGroup(row, '-hex', 'pdlOption')
call CheckGroup(row, 'iRead', 'pdlProcedure')
call CheckGroup(row, 'iWrite', 'pdlName')
call CheckGroup(row + 2, 'iRead', 'pdlName')
call CheckGroup(row + 2, 'iApply', 'pdlCommand')
call CheckGroup(row + 4, 'iWrite', 'pdlCommand')
" A literal bracket inside the computation cannot close or extend the call.
for query in ['format %s [string trim $x \]]', 'format %s [string trim $x \[]',
      \ 'format %d [scan \] %c]', 'format %d [scan \[ %c]',
      \ 'format %s [iGetReadData r\[7:0\] -hex]', 'format %d [llength {a ]}]',
      \ 'format %s [lindex {unit ]} 0]', 'lindex {unit [} 0',
      \ 'llength {a [}', 'format %.0s {a ]}', 'format %s [string trim $x {]}]']
  call setline(line('$'), 'iCall run[' . query . ']::iRead iWrite; iApply')
  call CheckGroup(line('$'), 'iRead', 'pdlProcedure')
  call CheckGroup(line('$'), 'iWrite', 'pdlName')
  call CheckGroup(line('$'), 'iApply', 'pdlCommand')
  call append('$', '')
endfor
" A computed definition takes formal parameters where a call takes operands.
for command in ['iProc', 'iTopProc']
  let row = line('$')
  call setline(row, [command . ' run[format %d [llength [list $n]]]iRead {iWrite} {iApply}',
        \ command . ' [format %s $name] {{iRead 0}} {# "iReset', '  iWrite r 1; iApply', '}',
        \ command . ' \', '  unit[', '    format %d $n', '  ]_run {iScan} {iReset}', ''])
  call CheckGroup(row, '$n', 'tclVarRef')
  call CheckGroup(row, 'iRead', 'pdlProcedure')
  call CheckGroup(row, 'iWrite', 'pdlName')
  call CheckGroup(row, 'iApply', 'pdlCommand')
  call CheckGroup(row + 1, 'iRead', 'pdlName')
  call CheckGroup(row + 1, 'iReset', 'tclComment')
  call CheckGroup(row + 2, 'iWrite', 'pdlCommand')
  call CheckGroup(row + 2, 'iApply', 'pdlCommand')
  call CheckGroup(row + 4, '\', 'tclLineContinue')
  call CheckGroup(row + 5, 'unit', 'pdlProcedure')
  call CheckGroup(row + 6, 'format', 'tclCommand')
  call CheckGroup(row + 7, '_run', 'pdlProcedure')
  call CheckGroup(row + 7, 'iScan', 'pdlName')
  call CheckGroup(row + 7, 'iReset', 'pdlCommand')
endfor
let row = line('$')
call setline(row, ['iScan tap 8 -si {0x01}; iApply; iReset',
      \ 'iCall [format %d [iGetReadData r]].iRead iWrite',
      \ 'proc iWrite {{a {iRead iApply}}} {iRead r 1; iApply}',
      \ 'iScan.mock tap 8 -si {0x01}; iReset',
      \ 'iScan$mode tap 8 -si {0x01}; iReset',
      \ 'mock-iScan tap 8 -si {0x01}; iReset',
      \ 'iScanner tap 8 -si {0x01}; iReset',
      \ 'mock:iScan tap 8 -si {0x01}; iReset',
      \ '::iScan tap 8 -si {0x01}; ::iApply',
      \ 'proc iWrite {{a iRead} {#x iWrite}} {iRead r; iApply}'])
call CheckGroup(row, 'iScan', 'pdlCommand')
call CheckGroup(row, '{0x01}', 'pdlNumber')
call CheckGroup(row, 'iApply', 'pdlCommand')
call CheckGroup(row, 'iReset', 'pdlCommand')
call CheckGroup(row + 1, 'iGetReadData', 'pdlCommand')
call CheckGroup(row + 1, 'iRead', 'pdlProcedure')
call CheckGroup(row + 1, 'iWrite', 'pdlName')
call CheckGroup(row + 2, 'iWrite', '')
call CheckGroup(row + 2, 'iRead r', 'pdlCommand')
for offset in range(3, 7)
  call CheckGroup(row + offset, 'iScan', '')
  call CheckGroup(row + offset, '{0x01}', '')
  call CheckGroup(row + offset, 'iReset', 'pdlCommand')
endfor
call CheckGroup(row + 8, 'iScan', 'pdlCommand')
call CheckGroup(row + 8, '{0x01}', 'pdlNumber')
call CheckGroup(row + 8, 'iApply', 'pdlCommand')
call CheckGroup(row + 9, '#x', '')
call CheckGroup(row + 9, 'iApply', 'pdlCommand')
for name in ['::${ns}::iWrite', '[format %d $n]::iWrite', '${name}']
  call append('$', 'proc ' . name . ' {iRead} {iRead r; iApply}')
  if name =~# 'iWrite'
    call CheckGroup(line('$'), 'iWrite', '')
  endif
  call CheckGroup(line('$'), 'iRead}', '')
  call CheckGroup(line('$'), 'iRead r', 'pdlCommand')
  call CheckGroup(line('$'), 'iApply', 'pdlCommand')
endfor

" IEEE 8.2. A grouped name is one Tcl word before the parameter list.
for command in ['iProc', 'iTopProc']
  execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/grouped-' . command . '.pdl')
  call setline(1, [command . ' {iRead} {iApply} {iReset}',
        \ command . ' ::iCall {{iWrite 0}} {iApply}',
        \ 'iCall ::iRead iWrite; ::iApply',
        \ command . ' "iRead" {iApply} {iReset}', 'iScan s 4 -si {0xA}',
        \ command . ' \', '"run[format %d $n]" {iWrite} {# "iRead',
        \ '  iApply', '}', 'iReset'])
  call CheckGroup(1, 'iRead', 'pdlMessage')
  call CheckGroup(1, 'iApply', 'pdlName')
  call CheckGroup(1, 'iReset', 'pdlCommand')
  call CheckGroup(2, 'iCall', 'pdlProcedure')
  call CheckGroup(2, 'iWrite', 'pdlName')
  call CheckGroup(2, 'iApply', 'pdlCommand')
  call CheckGroup(3, 'iRead', 'pdlProcedure')
  call CheckGroup(3, 'iWrite', 'pdlName')
  call CheckGroup(3, 'iApply', 'pdlCommand')
  call CheckGroup(4, 'iRead', 'tclString')
  call CheckGroup(4, 'iApply', 'pdlName')
  call CheckGroup(4, 'iReset', 'pdlCommand')
  call CheckGroup(5, '{0xA}', 'pdlNumber')
  call CheckGroup(7, 'format', 'tclCommand')
  call CheckGroup(7, '$n', 'tclVarRef')
  call CheckGroup(7, 'iWrite', 'pdlName')
  call CheckGroup(7, 'iRead', 'tclComment')
  call CheckGroup(8, 'iApply', 'pdlCommand')
  call CheckGroup(10, 'iReset', 'pdlCommand')
endfor

" Force syntax queries across representative ~1 MB buffers, not just file loading.
let timings = []
for language in ['icl', 'pdl']
  execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/large.' . language)
  let sample = language ==# 'icl'
        \ ? "ScanRegister reg[31:0] { ScanInSource scan_in; CaptureSource data_in; ResetValue 32'h00000000; } // note"
        \ : 'iWrite instrument.register[31:0] 0x12345678; iRead instrument.register[31:0] 0x12345678; iApply; # note'
  call setline(1, repeat([sample], 10000))
  let started = reltime()
  let expected = language ==# 'icl' ? 'iclDeclaration' : 'pdlCommand'
  for line in range(1, line('$'))
    call assert_equal(expected, synIDattr(synID(line, 1, 1), 'name'))
    call synID(line, strlen(sample), 1)
  endfor
  call add(timings, printf('%s bytes=%d seconds=%s', language,
        \ (strlen(sample) + 1) * line('$'), reltimestr(reltime(started))))
endfor
call writefile(timings, $ICL_PDL_TEMP . '/timings')
let helpfile = globpath(&runtimepath, 'doc/vim-icl-pdl-modern.txt', 0, 1)[0]

" A missing editor runtime should be visible without losing PDL commands.
enew!
call setline(1, 'iWrite r $arg')
let saved_runtimepath = &runtimepath
let &runtimepath = fnamemodify(helpfile, ':h:h')
call assert_notmatch('vim-icl-pdl-modern.*syntax/tcl\.vim', execute('messages'))
setlocal syntax=pdl
call assert_match('vim-icl-pdl-modern.*syntax/tcl\.vim', execute('messages'))
call CheckGroup(1, 'iWrite', 'pdlCommand')
let &runtimepath = saved_runtimepath
setlocal syntax=pdl
call CheckGroup(1, 'iWrite', 'pdlCommand')
call CheckGroup(1, '$arg', 'tclVarRef')

execute 'helptags ' . fnameescape(fnamemodify(helpfile, ':h'))
help vim-icl-pdl-modern
call assert_equal('help', &filetype)
call assert_equal('vim-icl-pdl-modern.txt', expand('%:t'))

call writefile(v:errors, $ICL_PDL_RESULT)
if !empty(v:errors)
  cquit
endif
qa!
