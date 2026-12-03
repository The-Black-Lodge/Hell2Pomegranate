#!/usr/bin/perl
# Reads the rom.memory support sample with only core modules. ./run-tests runs this.
use strict;
use warnings;
use JSON::PP ();

my $repo = $ENV{REPO} // die "REPO is not set\n";
my $path = "$repo/data/hell2pomegranate-memory-support.sample.json";
open my $fh, '<:raw', $path or die "cannot read $path: $!\n";
local $/;
my $text = <$fh>;
close $fh;

my $json = JSON::PP->new->utf8->decode($text);
die "format must be 1\n" unless defined $json->{format} && $json->{format} == 1;
die "Hell2Pomegranate missing\n" unless $json->{hell2pomegranate};
die "commit missing\n" unless defined $json->{commit};
die "functions missing\n" unless ref $json->{functions} eq 'ARRAY' && @{$json->{functions}};
die "patterns missing\n" unless ref $json->{patterns} eq 'ARRAY' && @{$json->{patterns}};
die "mid_hooks missing\n" unless ref $json->{mid_hooks} eq 'ARRAY' && @{$json->{mid_hooks}};

for my $fn (@{$json->{functions}}) {
	die "function row incomplete\n" unless $fn->{name} && $fn->{status} && $fn->{limits} && $fn->{errors};
	die "bad status $fn->{status}\n" unless $fn->{status} =~ /^(fully_supported|partly_supported|unsupported)$/;
}
for my $p (@{$json->{patterns}}) {
	die "pattern row incomplete\n" unless $p->{pattern} && $p->{match} && $p->{mac_symbol} && $p->{tested_with};
	die "match must be exact_normalised\n" unless $p->{match} eq 'exact_normalised';
}
for my $h (@{$json->{mid_hooks}}) {
	die "mid_hook incomplete\n" unless $h->{mac_symbol} && defined $h->{windows_offset} && $h->{enforced} && $h->{tested_with} && $h->{patch_id};
	die "enforced must not be confused with Works\n" if exists $h->{Works} || exists $h->{works};
}

# Damaged and unsupported formats
eval { JSON::PP->new->utf8->decode('{') };
die "damaged JSON should fail\n" unless $@;
my $bad = JSON::PP->new->utf8->decode('{"format":2,"hell2pomegranate":"x","commit":"","functions":[],"patterns":[],"mid_hooks":[]}');
die "unsupported format should be rejected by callers\n" if $bad->{format} == 1;
